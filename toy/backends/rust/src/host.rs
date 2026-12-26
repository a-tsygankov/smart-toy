//! Runs the toy's WebAssembly: its memory, its threads, and what it asks of
//! the program around it (`toy/backends/web/src/wasi_host.hpp`).
//!
//! The module gets no files, no environment and no network of its own. A
//! request goes through [`Services::http`], which decides where it may go.

use std::sync::atomic::{AtomicI32, Ordering};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Instant, SystemTime, UNIX_EPOCH};

use anyhow::{Context, Result, anyhow, bail};
use wasmtime::{
    Cache, CacheConfig, Caller, Config, Engine, Instance, InstancePre, Linker, MemoryType, Module,
    SharedMemory, Store,
};

/// The module `build.rs` made.
static WASM: &[u8] = include_bytes!(env!("TOY_HOST_WASM_FILE"));

const EBADF: i32 = 8;
const EINVAL: i32 = 28;
const EFAULT: i32 = 21;

/// A request of the brain to a language model.
pub struct HttpRequest {
    pub method: String,
    pub url: String,
    pub body: Option<String>,
    pub timeout_ms: u64,
}

/// What came back. `status` 0: nothing did, and `body` says why.
#[derive(Debug, Default, Clone, PartialEq, Eq)]
pub struct HttpReply {
    pub status: u16,
    pub body: String,
    pub retry_after_s: i32,
}

/// How far the speech for the toy's line is.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum VoicePoll {
    Busy,
    /// No voice, or it failed: the toy babbles.
    Babble,
    /// This many samples are ready to read.
    Ready(usize),
}

/// What the toy needs from the program. Called on the toy's own threads.
pub trait Services: Send + Sync {
    fn http(&self, request: HttpRequest) -> HttpReply;
    fn transcribe(&self, pcm: &[i16], rate: u32, lang: &str) -> String;
    fn voice_start(&self, text: &str, lang: &str, rate: u32);
    fn voice_poll(&self) -> VoicePoll;
    /// The samples [`VoicePoll::Ready`] announced.
    fn voice_take(&self) -> Vec<i16>;
    fn voice_cancel(&self);
}

struct Shared {
    engine: Engine,
    memory: GuestMemory,
    services: Arc<dyn Services>,
    /// Set once, right after the linker is complete; threads start from it.
    template: OnceLock<InstancePre<State>>,
    last_thread: AtomicI32,
    started: Instant,
    failure: Mutex<Option<String>>,
}

/// What every instance (one a thread) carries.
struct State {
    shared: Arc<Shared>,
}

/// The memory all the toy's threads share.
#[derive(Clone)]
struct GuestMemory(SharedMemory);

impl GuestMemory {
    fn range(&self, at: u32, len: usize) -> Result<*mut u8> {
        let data = self.0.data();
        let start = at as usize;
        let end = start.checked_add(len).context("address overflow")?;
        if end > data.len() {
            bail!("the toy named memory it does not have ({start}..{end})");
        }
        Ok(data.as_ptr().cast_mut().cast::<u8>().wrapping_add(start))
    }

    fn read(&self, at: u32, len: usize) -> Result<Vec<u8>> {
        let from = self.range(at, len)?;
        let mut out = vec![0u8; len];
        // SAFETY: `range` checked the bounds, shared memory never moves or
        // shrinks, and `out` is new. The toy hands over a buffer only while it
        // waits for the call that reads it, so no other thread writes it.
        unsafe { std::ptr::copy_nonoverlapping(from, out.as_mut_ptr(), len) };
        Ok(out)
    }

    fn write(&self, at: u32, bytes: &[u8]) -> Result<()> {
        let to = self.range(at, bytes.len())?;
        // SAFETY: as in `read`; the buffer belongs to the waiting caller.
        unsafe { std::ptr::copy_nonoverlapping(bytes.as_ptr(), to, bytes.len()) };
        Ok(())
    }

    fn read_u32(&self, at: u32) -> Result<u32> {
        let b = self.read(at, 4)?;
        Ok(u32::from_le_bytes([b[0], b[1], b[2], b[3]]))
    }

    /// Text up to its final zero.
    fn read_text(&self, at: u32) -> Result<String> {
        let mut bytes = Vec::new();
        let mut from = at;
        loop {
            let left = self.0.data_size().saturating_sub(from as usize).min(256);
            if left == 0 {
                bail!("text without an end");
            }
            let part = self.read(from, left)?;
            if let Some(end) = part.iter().position(|b| *b == 0) {
                bytes.extend_from_slice(&part[..end]);
                return Ok(String::from_utf8_lossy(&bytes).into_owned());
            }
            bytes.extend_from_slice(&part);
            from += left as u32;
        }
    }

    fn read_pcm(&self, at: u32, count: usize) -> Result<Vec<i16>> {
        let bytes = self.read(at, count.checked_mul(2).context("too much sound")?)?;
        Ok(bytes
            .as_chunks::<2>()
            .0
            .iter()
            .map(|b| i16::from_le_bytes([b[0], b[1]]))
            .collect())
    }

    fn write_pcm(&self, at: u32, pcm: &[i16]) -> Result<()> {
        let bytes: Vec<u8> = pcm.iter().flat_map(|s| s.to_le_bytes()).collect();
        self.write(at, &bytes)
    }
}

/// The toy's main instance. Its functions are called from one thread.
pub struct Host {
    store: Store<State>,
    instance: Instance,
}

impl Host {
    /// Loads the module and starts it; the toy itself starts later.
    ///
    /// # Errors
    ///
    /// When the module cannot be compiled or does not start.
    pub fn new(services: Arc<dyn Services>) -> Result<Self> {
        let mut config = Config::new();
        config.wasm_threads(true).shared_memory(true);
        // Compiling takes a second or two; the next start reuses the result.
        if let Ok(cache) = Cache::new(CacheConfig::new()) {
            config.cache(Some(cache));
        }
        let engine = Engine::new(&config)?;
        let module =
            Module::new(&engine, WASM).map_err(|e| anyhow!("the toy's WebAssembly: {e:?}"))?;
        let wanted = module
            .imports()
            .find_map(|i| i.ty().memory().cloned())
            .context("the toy's WebAssembly does not take a memory")?;
        let maximum = u32::try_from(wanted.maximum().context("the shared memory has no limit")?)?;
        let ty = MemoryType::shared(u32::try_from(wanted.minimum())?, maximum)?;
        let memory = SharedMemory::new(&engine, ty)?;

        let shared = Arc::new(Shared {
            engine: engine.clone(),
            memory: GuestMemory(memory.clone()),
            services,
            template: OnceLock::new(),
            last_thread: AtomicI32::new(0),
            started: Instant::now(),
            failure: Mutex::new(None),
        });
        let mut store = Store::new(
            &engine,
            State {
                shared: Arc::clone(&shared),
            },
        );
        let mut linker = Linker::new(&engine);
        linker.define(&store, "env", "memory", memory)?;
        link_wasi(&mut linker)?;
        link_services(&mut linker)?;
        // The rest of WASI is about files; the toy keeps nothing in files here.
        linker.define_unknown_imports_as_traps(&module)?;
        let template = linker.instantiate_pre(&module)?;
        let instance = template.instantiate(&mut store)?;
        if shared.template.set(template).is_err() {
            unreachable!("the template is set once, here");
        }
        instance
            .get_typed_func::<(), ()>(&mut store, "_initialize")?
            .call(&mut store, ())?;
        Ok(Self { store, instance })
    }

    /// Calls one of the toy's functions.
    ///
    /// # Errors
    ///
    /// When it does not exist with these types, or crashes.
    pub fn call<P, R>(&mut self, name: &str, params: P) -> Result<R>
    where
        P: wasmtime::WasmParams,
        R: wasmtime::WasmResults,
    {
        let f = self
            .instance
            .get_typed_func::<P, R>(&mut self.store, name)?;
        f.call(&mut self.store, params)
            .map_err(|e| anyhow!("{name}: {e:?}"))
    }

    fn memory(&self) -> &GuestMemory {
        &self.store.data().shared.memory
    }

    /// Copies bytes into the toy's memory; free them with [`Host::free`].
    ///
    /// # Errors
    ///
    /// When the toy is out of memory.
    pub fn alloc(&mut self, bytes: &[u8]) -> Result<u32> {
        let at: u32 = self.call("malloc", u32::try_from(bytes.len().max(1))?)?;
        if at == 0 {
            bail!("the toy is out of memory");
        }
        self.memory().write(at, bytes)?;
        Ok(at)
    }

    /// Gives memory back to the toy.
    ///
    /// # Errors
    ///
    /// When the toy's allocator finds itself damaged.
    pub fn free(&mut self, at: u32) -> Result<()> {
        self.call("free", at)
    }

    /// Reads bytes of the toy's memory.
    ///
    /// # Errors
    ///
    /// When the range is outside of it.
    pub fn read(&self, at: u32, len: usize) -> Result<Vec<u8>> {
        self.memory().read(at, len)
    }

    /// Reads samples from the toy's memory.
    ///
    /// # Errors
    ///
    /// When the range is outside of it.
    pub fn read_pcm(&self, at: u32, count: usize) -> Result<Vec<i16>> {
        self.memory().read_pcm(at, count)
    }

    /// Takes text the toy allocated for us.
    ///
    /// # Errors
    ///
    /// When the address is wrong.
    pub fn take_text(&mut self, at: u32) -> Result<String> {
        if at == 0 {
            return Ok(String::new());
        }
        let text = self.memory().read_text(at)?;
        self.free(at)?;
        Ok(text)
    }

    /// Why one of the toy's threads crashed, once.
    pub fn take_failure(&self) -> Option<String> {
        lock(&self.store.data().shared.failure).take()
    }
}

/// A panic elsewhere must not take the lock with it: the data is still whole.
pub(crate) fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(std::sync::PoisonError::into_inner)
}

/// Starts a thread of the toy: a second instance over the same memory.
fn spawn_thread(shared: &Arc<Shared>, arg: i32) -> i32 {
    const TOO_MANY: i32 = -6; // EAGAIN, as wasi-threads wants it: negative
    let Ok(tid) = shared
        .last_thread
        .try_update(Ordering::Relaxed, Ordering::Relaxed, |n| {
            (n < 0x1FFF_FFFF).then_some(n + 1)
        })
    else {
        return TOO_MANY;
    };
    let tid = tid + 1;
    let shared = Arc::clone(shared);
    let body = move || {
        let run = || -> Result<()> {
            let mut store = Store::new(
                &shared.engine,
                State {
                    shared: Arc::clone(&shared),
                },
            );
            let template = shared.template.get().context("a thread before the start")?;
            let instance = template.instantiate(&mut store)?;
            let entry =
                instance.get_typed_func::<(i32, i32), ()>(&mut store, "wasi_thread_start")?;
            entry
                .call(&mut store, (tid, arg))
                .map_err(|e| anyhow!("{e:?}"))
        };
        if let Err(e) = run() {
            *lock(&shared.failure) = Some(format!("a thread of the toy stopped: {e}"));
        }
    };
    match std::thread::Builder::new()
        .name(format!("toy-{tid}"))
        .spawn(body)
    {
        Ok(_) => tid,
        Err(_) => TOO_MANY,
    }
}

fn link_wasi(linker: &mut Linker<State>) -> Result<()> {
    const WASI: &str = "wasi_snapshot_preview1";
    linker.func_wrap("wasi", "thread-spawn", |c: Caller<'_, State>, arg: i32| {
        spawn_thread(&c.data().shared, arg)
    })?;
    linker.func_wrap(
        WASI,
        "environ_sizes_get",
        |c: Caller<'_, State>, count: u32, size: u32| {
            let m = &c.data().shared.memory;
            errno(
                m.write(count, &[0; 4])
                    .and_then(|()| m.write(size, &[0; 4])),
            )
        },
    )?;
    linker.func_wrap(WASI, "environ_get", |_: u32, _: u32| 0i32)?;
    linker.func_wrap(
        WASI,
        "clock_time_get",
        |c: Caller<'_, State>, id: i32, _: i64, out: u32| {
            let shared = &c.data().shared;
            let ns = match id {
                0 => SystemTime::now()
                    .duration_since(UNIX_EPOCH)
                    .unwrap_or_default()
                    .as_nanos(),
                1 => shared.started.elapsed().as_nanos(),
                _ => return EINVAL,
            };
            errno(shared.memory.write(out, &(ns as u64).to_le_bytes()))
        },
    )?;
    // The C library's own messages (an abort, a failed assert).
    linker.func_wrap(
        WASI,
        "fd_write",
        |c: Caller<'_, State>, fd: i32, parts: u32, n: u32, written: u32| {
            if fd != 1 && fd != 2 {
                return EBADF;
            }
            let m = &c.data().shared.memory;
            let all = || -> Result<()> {
                let mut text = Vec::new();
                for i in 0..n {
                    let part = parts + i * 8;
                    text.extend(m.read(m.read_u32(part)?, m.read_u32(part + 4)? as usize)?);
                }
                eprint!("{}", String::from_utf8_lossy(&text));
                m.write(written, &u32::try_from(text.len())?.to_le_bytes())
            };
            errno(all())
        },
    )?;
    linker.func_wrap(
        WASI,
        "fd_fdstat_get",
        |c: Caller<'_, State>, fd: i32, out: u32| {
            if !(0..=2).contains(&fd) {
                return EBADF;
            }
            let mut stat = [0u8; 24];
            stat[0] = 2; // a character device
            errno(c.data().shared.memory.write(out, &stat))
        },
    )?;
    linker.func_wrap(WASI, "fd_prestat_get", |_: i32, _: u32| EBADF)?; // no folders
    linker.func_wrap(WASI, "fd_close", |_: i32| EBADF)?;
    linker.func_wrap(WASI, "fd_seek", |_: i32, _: i64, _: i32, _: u32| EBADF)?;
    linker.func_wrap(WASI, "sched_yield", || {
        std::thread::yield_now();
        0i32
    })?;
    linker.func_wrap(WASI, "proc_exit", |code: i32| -> wasmtime::Result<()> {
        Err(wasmtime::Error::msg(format!(
            "the toy ended itself (code {code})"
        )))
    })?;
    Ok(())
}

fn errno(r: Result<()>) -> i32 {
    if r.is_ok() { 0 } else { EFAULT }
}

fn link_services(linker: &mut Linker<State>) -> Result<()> {
    const HOST: &str = "toy_host";
    let bad = |e: anyhow::Error| wasmtime::Error::msg(format!("{e:#}"));
    linker.func_wrap(
        HOST,
        "http",
        move |mut c: Caller<'_, State>,
              method: u32,
              url: u32,
              body: u32,
              timeout: i32,
              out: u32,
              retry: u32| {
            let shared = Arc::clone(&c.data().shared);
            let m = &shared.memory;
            let request = HttpRequest {
                method: m.read_text(method).map_err(bad)?,
                url: m.read_text(url).map_err(bad)?,
                body: if body == 0 {
                    None
                } else {
                    Some(m.read_text(body).map_err(bad)?)
                },
                timeout_ms: u64::try_from(timeout).unwrap_or(0),
            };
            let reply = shared.services.http(request);
            let text = give_text(&mut c, &reply.body).map_err(bad)?;
            m.write(out, &text.to_le_bytes()).map_err(bad)?;
            m.write(retry, &reply.retry_after_s.to_le_bytes())
                .map_err(bad)?;
            Ok::<i32, wasmtime::Error>(i32::from(reply.status))
        },
    )?;
    linker.func_wrap(
        HOST,
        "transcribe",
        move |mut c: Caller<'_, State>, pcm: u32, count: i32, rate: u32, lang: u32| {
            let shared = Arc::clone(&c.data().shared);
            let pcm = shared
                .memory
                .read_pcm(pcm, usize::try_from(count).unwrap_or(0))
                .map_err(bad)?;
            let lang = shared.memory.read_text(lang).map_err(bad)?;
            let words = shared.services.transcribe(&pcm, rate, &lang);
            give_text(&mut c, &words).map_err(bad)
        },
    )?;
    linker.func_wrap(
        HOST,
        "voice_start",
        move |c: Caller<'_, State>, text: u32, lang: u32, rate: u32| {
            let shared = &c.data().shared;
            let text = shared.memory.read_text(text).map_err(bad)?;
            let lang = shared.memory.read_text(lang).map_err(bad)?;
            shared.services.voice_start(&text, &lang, rate);
            Ok::<(), wasmtime::Error>(())
        },
    )?;
    linker.func_wrap(HOST, "voice_poll", |c: Caller<'_, State>| {
        match c.data().shared.services.voice_poll() {
            VoicePoll::Busy => -1i32,
            VoicePoll::Babble => -2,
            VoicePoll::Ready(n) => i32::try_from(n).unwrap_or(-2),
        }
    })?;
    linker.func_wrap(
        HOST,
        "voice_read",
        move |c: Caller<'_, State>, out: u32, count: i32| {
            let shared = &c.data().shared;
            // The toy asked how many first, but another line may have begun since.
            let mut pcm = shared.services.voice_take();
            pcm.resize(usize::try_from(count).unwrap_or(0), 0);
            shared.memory.write_pcm(out, &pcm).map_err(bad)
        },
    )?;
    linker.func_wrap(HOST, "voice_cancel", |c: Caller<'_, State>| {
        c.data().shared.services.voice_cancel()
    })?;
    linker.func_wrap(HOST, "utc_offset", || {
        time::OffsetDateTime::now_local().map_or(0, |t| t.offset().whole_seconds())
    })?;
    Ok(())
}

/// Text in memory the toy frees.
fn give_text(c: &mut Caller<'_, State>, text: &str) -> Result<u32> {
    let malloc = c
        .get_export("malloc")
        .and_then(wasmtime::Extern::into_func)
        .context("the toy has no malloc")?
        .typed::<u32, u32>(&mut *c)?;
    let mut bytes = text.as_bytes().to_vec();
    bytes.push(0);
    let at = malloc.call(&mut *c, u32::try_from(bytes.len())?)?;
    if at == 0 {
        bail!("the toy is out of memory");
    }
    c.data().shared.memory.write(at, &bytes)?;
    Ok(at)
}
