//! The window on Windows without a graphics chip: the same egui, painted by
//! [`crate::paint`] and handed to Windows as a picture.

use std::time::{Duration, Instant};

use anyhow::{Context as _, Result, anyhow};
use eframe::egui::{self, ViewportBuilder, ViewportId, ViewportInfo};
use eframe::wgpu;
use egui_winit::winit::application::ApplicationHandler;
use egui_winit::winit::event::{StartCause, WindowEvent};
use egui_winit::winit::event_loop::{ActiveEventLoop, ControlFlow, EventLoop, EventLoopProxy};
use egui_winit::winit::raw_window_handle::{HasWindowHandle as _, RawWindowHandle};
use egui_winit::winit::window::{Window, WindowId};
use egui_winit::{State, accesskit_winit};
use windows_sys::Win32::Graphics::Gdi;

use crate::app::App;
use crate::paint::{Area, Canvas};

/// How the program talks to the graphics chip: DirectX 12, unless `WGPU_BACKEND`
/// says otherwise. Every Windows 11 driver has it, and Vulkan is one more driver
/// to trust: that of UTM's virtual machines ends the program when it closes.
pub fn interfaces() -> wgpu::Backends {
    wgpu::Backends::from_env().unwrap_or(wgpu::Backends::DX12)
}

/// Whether this computer has a graphics chip, not one Windows imitates.
pub fn has_chip() -> bool {
    let mut wanted = wgpu::InstanceDescriptor::new_without_display_handle_from_env();
    wanted.backends = interfaces();
    let instance = wgpu::Instance::new(wanted);
    pollster::block_on(instance.enumerate_adapters(interfaces()))
        .iter()
        .any(|a| a.get_info().device_type != wgpu::DeviceType::Cpu)
}

enum Message {
    Repaint(Instant),
    Access(accesskit_winit::Event),
}

impl From<accesskit_winit::Event> for Message {
    fn from(event: accesskit_winit::Event) -> Self {
        Self::Access(event)
    }
}

/// Opens the window; returns when it closes.
pub fn run(
    window: ViewportBuilder,
    start: impl FnOnce(&egui::Context) -> Result<App>,
) -> Result<()> {
    let events = EventLoop::<Message>::with_user_event().build()?;
    let ctx = egui::Context::default();
    ctx.add_font_provider(std::sync::Arc::new(
        egui_system_font_provider::SystemFontProvider::new(),
    ));
    let proxy = events.create_proxy();
    let wake = proxy.clone();
    ctx.set_request_repaint_callback(move |info| {
        // A day is as good as never, and always fits a clock.
        let delay = info.delay.min(Duration::from_secs(86_400));
        let _ = wake.send_event(Message::Repaint(Instant::now() + delay));
    });
    let mut plain = Plain {
        ctx,
        proxy,
        builder: window,
        start: Some(start),
        open: None,
        next: None,
        failure: None,
    };
    events.run_app(&mut plain)?;
    if let Some(open) = &mut plain.open {
        open.app.end();
    }
    plain.failure.map_or(Ok(()), Err)
}

struct Plain<F> {
    ctx: egui::Context,
    proxy: EventLoopProxy<Message>,
    builder: ViewportBuilder,
    start: Option<F>,
    open: Option<Open>,
    next: Option<Instant>,
    failure: Option<anyhow::Error>,
}

struct Open {
    window: Window,
    state: State,
    info: ViewportInfo,
    app: App,
    canvas: Canvas,
}

impl<F: FnOnce(&egui::Context) -> Result<App>> Plain<F> {
    fn open(&mut self, events: &ActiveEventLoop) -> Result<()> {
        let Some(start) = self.start.take() else {
            return Ok(());
        };
        // Screen readers need to be told before the window shows.
        let builder = self.builder.clone().with_visible(false);
        let window = egui_winit::create_window(&self.ctx, events, &builder)?;
        let mut state = State::new(
            self.ctx.clone(),
            ViewportId::ROOT,
            &window,
            Some(window.scale_factor() as f32),
            window.theme(),
            Some(8192),
        );
        state.init_accesskit(events, &window, self.proxy.clone());
        let mut info = ViewportInfo::default();
        egui_winit::update_viewport_info(&mut info, &self.ctx, &window, true);
        let app = start(&self.ctx)?;
        let mut open = Open {
            window,
            state,
            info,
            app,
            canvas: Canvas::default(),
        };
        open.paint(&self.ctx)?;
        open.window.set_visible(true);
        self.open = Some(open);
        Ok(())
    }

    fn sooner(&mut self, at: Instant) {
        self.next = Some(self.next.map_or(at, |next| next.min(at)));
    }

    fn stop(&mut self, events: &ActiveEventLoop, result: Result<()>) {
        if let Err(e) = result {
            self.failure = Some(e);
            events.exit();
        }
    }
}

impl Open {
    fn paint(&mut self, ctx: &egui::Context) -> Result<()> {
        let size = self.window.inner_size();
        let size = [size.width as usize, size.height as usize];
        if size.contains(&0) || self.window.is_minimized() == Some(true) {
            return Ok(());
        }
        egui_winit::update_viewport_info(&mut self.info, ctx, &self.window, false);
        let mut input = self.state.take_egui_input(&self.window);
        input.viewports = std::iter::once((ViewportId::ROOT, self.info.clone())).collect();
        let app = &mut self.app;
        let mut output = ctx.run_ui(input, |ui| app.show(ui));
        self.state
            .handle_platform_output(&self.window, std::mem::take(&mut output.platform_output));
        let areas = self.canvas.paint(ctx, output, size);
        self.hand_over(&areas)
    }

    /// Gives the parts that changed to Windows.
    fn hand_over(&self, areas: &[Area]) -> Result<()> {
        let RawWindowHandle::Win32(handle) = self.window.window_handle()?.as_raw() else {
            return Err(anyhow!("this is not a window of Windows"));
        };
        let window = handle.hwnd.get() as *mut std::ffi::c_void;
        let [width, _] = self.canvas.size();
        // SAFETY: the window lives as long as `self`; the result is checked.
        let target = unsafe { Gdi::GetDC(window) };
        if target.is_null() {
            return Err(anyhow!("Windows gives no way to draw in the window"));
        }
        for a in areas {
            let rows = &self.canvas.points()[a.top * width..a.bottom * width];
            let (w, h) = ((a.right - a.left) as i32, (a.bottom - a.top) as i32);
            let about = Gdi::BITMAPINFO {
                bmiHeader: Gdi::BITMAPINFOHEADER {
                    biSize: size_of::<Gdi::BITMAPINFOHEADER>() as u32,
                    biWidth: width as i32,
                    biHeight: -h, // rows from the top
                    biPlanes: 1,
                    biBitCount: 32,
                    biCompression: Gdi::BI_RGB,
                    ..Default::default()
                },
                ..Default::default()
            };
            // SAFETY: `rows` holds exactly the `h` rows of `width` points that
            // `about` describes, and Windows only reads them during the call.
            unsafe {
                Gdi::StretchDIBits(
                    target,
                    a.left as i32,
                    a.top as i32,
                    w,
                    h,
                    a.left as i32,
                    0,
                    w,
                    h,
                    rows.as_ptr().cast(),
                    &raw const about,
                    Gdi::DIB_RGB_COLORS,
                    Gdi::SRCCOPY,
                );
            }
        }
        // SAFETY: `target` came from GetDC for this window and is not used again.
        unsafe { Gdi::ReleaseDC(window, target) };
        Ok(())
    }

    /// Windows lost what the window showed, or never had it.
    fn show_again(&self) -> Result<()> {
        let [right, bottom] = self.canvas.size();
        self.hand_over(&[Area {
            left: 0,
            top: 0,
            right,
            bottom,
        }])
    }
}

impl<F: FnOnce(&egui::Context) -> Result<App>> ApplicationHandler<Message> for Plain<F> {
    fn resumed(&mut self, events: &ActiveEventLoop) {
        let opened = self.open(events).context("the window");
        self.stop(events, opened);
    }

    fn new_events(&mut self, _: &ActiveEventLoop, cause: StartCause) {
        if matches!(cause, StartCause::ResumeTimeReached { .. }) {
            self.sooner(Instant::now());
        }
    }

    fn user_event(&mut self, _: &ActiveEventLoop, message: Message) {
        match message {
            Message::Repaint(at) => self.sooner(at),
            Message::Access(event) => {
                let Some(open) = &mut self.open else { return };
                match event.window_event {
                    accesskit_winit::WindowEvent::InitialTreeRequested => {
                        self.ctx.enable_accesskit();
                    }
                    accesskit_winit::WindowEvent::ActionRequested(request) => {
                        open.state.on_accesskit_action_request(request);
                    }
                    accesskit_winit::WindowEvent::AccessibilityDeactivated => {
                        self.ctx.disable_accesskit();
                    }
                }
                self.sooner(Instant::now());
            }
        }
    }

    fn window_event(&mut self, events: &ActiveEventLoop, _: WindowId, event: WindowEvent) {
        let Some(open) = &mut self.open else { return };
        match event {
            WindowEvent::CloseRequested => events.exit(),
            WindowEvent::RedrawRequested => {
                let shown = open.show_again();
                self.stop(events, shown);
            }
            event => {
                let asks = open.state.on_window_event(&open.window, &event).repaint;
                // While the edge is dragged, Windows does not come back here.
                if matches!(event, WindowEvent::Resized(_)) {
                    let painted = open.paint(&self.ctx);
                    self.stop(events, painted);
                } else if asks {
                    self.sooner(Instant::now());
                }
            }
        }
    }

    fn about_to_wait(&mut self, events: &ActiveEventLoop) {
        if self.next.is_some_and(|at| at <= Instant::now()) {
            self.next = None;
            if let Some(open) = &mut self.open {
                let painted = open.paint(&self.ctx);
                self.stop(events, painted);
            }
        }
        events.set_control_flow(self.next.map_or(ControlFlow::Wait, ControlFlow::WaitUntil));
    }
}
