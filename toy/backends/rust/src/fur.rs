//! Trumbo with a layered coat, drawn by the graphics chip: Metal on a Mac,
//! Vulkan or DirectX elsewhere. The same coat as on the hosted page
//! (`web/public/fur.js`, `trumbo-fur.js`); his pose comes from the toy.

use bytemuck::{Pod, Zeroable};
use eframe::egui::TextureId;
use eframe::egui_wgpu::RenderState;
use eframe::wgpu::{self, util::DeviceExt as _};

/// His mesh, which stays the same but for the folds of the mouth.
#[derive(Debug, Default)]
pub struct Mesh {
    /// Four numbers a vertex: the place.
    pub pos: Vec<i16>,
    /// The normal, and how open to the light the place is.
    pub nor: Vec<i8>,
    /// Bone, colour, length of hair, size.
    pub tag: Vec<u8>,
    pub solid: Vec<u16>,
    pub coat: Vec<u16>,
    pub bones: usize,
    pub ear_bones: [i32; 4],
    /// The first vertex of the folds.
    pub fold_from: usize,
}

/// How he is now.
#[derive(Debug, Default)]
pub struct Frame {
    pub material: i32,
    pub detailed: bool,
    pub rotation: f32,
    pub time: f32,
    /// Twelve numbers a bone, eight for the ears, four for the coat's mood and
    /// ten colours.
    pub pose: Vec<f32>,
    pub fold_pos: Vec<i16>,
    pub fold_nor: Vec<i8>,
}

struct Coat {
    length: f32,
    density: f32,
    thickness: f32,
    taper: f32,
    clump: f32,
    curl: f32,
    lean: f32,
    layers: u16,
    shine: f32,
    glow: f32,
    soft: f32,
}

/// By the number of the material. Smooth skin has no coat.
#[rustfmt::skip]
fn coat(material: i32) -> Option<Coat> {
    Some(match material {
        0 => Coat { length: 0.055, density: 66.0, thickness: 0.7, taper: 0.45, clump: 0.1, curl: 0.25, lean: 0.45, layers: 22, shine: 0.03, glow: 0.3, soft: 0.85 },
        1 => Coat { length: 0.17, density: 70.0, thickness: 0.62, taper: 0.7, clump: 0.6, curl: 0.0, lean: 0.9, layers: 44, shine: 0.2, glow: 0.35, soft: 0.0 },
        4 => Coat { length: 0.022, density: 130.0, thickness: 0.7, taper: 0.4, clump: 0.1, curl: 0.0, lean: 0.8, layers: 10, shine: 0.15, glow: 0.6, soft: 0.8 },
        6 => Coat { length: 0.06, density: 60.0, thickness: 0.62, taper: 0.65, clump: 0.5, curl: 0.0, lean: 1.1, layers: 22, shine: 0.12, glow: 0.35, soft: 0.6 },
        _ => return None,
    })
}

/// Whether the graphics chip can draw this material.
#[must_use]
pub fn has_coat(material: i32) -> bool {
    coat(material).is_some()
}

type Colours = [[f32; 4]; 12];

/// Colours of the roots and tips of the coat, from the toy's ten.
fn colours(ten: &[f32], material: i32) -> (Colours, Colours) {
    let shade = |c: [f32; 3], k: f32| [c[0] * k, c[1] * k, c[2] * k, 1.0];
    let mut root: Colours = [[0.0; 4]; 12];
    for (to, c) in root.iter_mut().zip(ten.as_chunks::<3>().0) {
        *to = shade(*c, 1.0);
    }
    root[10] = [0.1, 0.07, 0.06, 1.0]; // inside the trunk
    root[11] = shade([root[0][0], root[0][1], root[0][2]], 0.4); // folds of the mouth
    let mut tip = root;
    for i in [0, 1, 9] {
        for v in &mut tip[i][..3] {
            *v = (*v * 1.15).min(1.0) * 0.84 + 0.16;
        }
    }
    if material == 1 {
        // Long fur keeps the colours it has in the fur lab (bench/fur-lab, "Long", teal).
        let (r, t, belly) = (
            [0.196, 0.584, 0.631],
            [0.498, 0.792, 0.761],
            [0.902, 0.835, 0.659],
        );
        root[0] = shade(r, 1.0);
        root[1] = shade(belly, 1.0);
        root[8] = shade(r, 0.62);
        root[9] = shade(r, 0.8);
        root[11] = shade(r, 0.4);
        tip[0] = shade(t, 1.0);
        tip[1] = shade(belly, 1.0);
        tip[9] = shade(t, 0.8);
    }
    (root, tip)
}

/// `Scene` of the shader.
#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct Scene {
    view: [f32; 4],
    frame: [f32; 4],
    ground: [f32; 4],
    shape: [f32; 4],
    flow: [f32; 4],
    mood: [f32; 4],
    look: [f32; 4],
    ears: [f32; 8],
    ear_bones: [i32; 4],
    roots: Colours,
    tips: Colours,
}

const TILT: f32 = 0.19;
const CENTRE: f32 = 0.19;
const FLOOR: f32 = -0.95;
/// As large as the processor draws him.
const ZOOM: f32 = 0.3185;
const SAMPLES: u32 = 4;
/// egui takes only this one.
const COLOUR: wgpu::TextureFormat = wgpu::TextureFormat::Rgba8Unorm;
const DEPTH: wgpu::TextureFormat = wgpu::TextureFormat::Depth32Float;

struct Target {
    size: u32,
    shown: wgpu::TextureView,
    colour: wgpu::TextureView,
    depth: wgpu::TextureView,
}

/// Draws him into a texture that egui shows.
pub struct Fur {
    state: RenderState,
    back: wgpu::RenderPipeline,
    solid: wgpu::RenderPipeline,
    shell: wgpu::RenderPipeline,
    bind: wgpu::BindGroup,
    scene: wgpu::Buffer,
    bones: wgpu::Buffer,
    pos: wgpu::Buffer,
    nor: wgpu::Buffer,
    tag: wgpu::Buffer,
    solid_index: wgpu::Buffer,
    coat_index: wgpu::Buffer,
    counts: (u32, u32),
    bone_count: usize,
    ear_bones: [i32; 4],
    fold_from: usize,
    target: Option<Target>,
    texture: Option<TextureId>,
    /// Where the bones were: the coat follows with a delay, like hair on a spring.
    trail: Vec<f32>,
    drawn_at: f32,
}

impl Fur {
    #[must_use]
    pub fn new(state: &RenderState, mesh: &Mesh) -> Self {
        let device = &state.device;
        let buffer = |label, contents: &[u8], usage| {
            let usage = usage | wgpu::BufferUsages::COPY_DST;
            device.create_buffer_init(&wgpu::util::BufferInitDescriptor {
                label: Some(label),
                contents,
                usage,
            })
        };
        let vertex = wgpu::BufferUsages::VERTEX;
        let index = wgpu::BufferUsages::INDEX;
        let scene = buffer(
            "fur scene",
            bytemuck::bytes_of(&Scene::zeroed()),
            wgpu::BufferUsages::UNIFORM,
        );
        let room = vec![0u8; mesh.bones * 2 * 4 * 16];
        let bones = buffer("fur bones", &room, wgpu::BufferUsages::STORAGE);
        let sampler = device.create_sampler(&wgpu::SamplerDescriptor {
            address_mode_u: wgpu::AddressMode::Repeat,
            address_mode_v: wgpu::AddressMode::Repeat,
            address_mode_w: wgpu::AddressMode::Repeat,
            mag_filter: wgpu::FilterMode::Linear,
            min_filter: wgpu::FilterMode::Linear,
            ..Default::default()
        });
        let strands = volume(state, 80, 16, Kind::Strands);
        let clumps = volume(state, 32, 8, Kind::Locks);

        let entry = |binding, visibility, ty| wgpu::BindGroupLayoutEntry {
            binding,
            visibility,
            ty,
            count: None,
        };
        let (vs, fs) = (wgpu::ShaderStages::VERTEX, wgpu::ShaderStages::FRAGMENT);
        let buffer_type = |ty| wgpu::BindingType::Buffer {
            ty,
            has_dynamic_offset: false,
            min_binding_size: None,
        };
        let cube = wgpu::BindingType::Texture {
            sample_type: wgpu::TextureSampleType::Float { filterable: true },
            view_dimension: wgpu::TextureViewDimension::D3,
            multisampled: false,
        };
        let layout = device.create_bind_group_layout(&wgpu::BindGroupLayoutDescriptor {
            label: Some("fur"),
            entries: &[
                entry(0, vs | fs, buffer_type(wgpu::BufferBindingType::Uniform)),
                entry(
                    1,
                    vs,
                    buffer_type(wgpu::BufferBindingType::Storage { read_only: true }),
                ),
                entry(2, fs, cube),
                entry(3, fs, cube),
                entry(
                    4,
                    fs,
                    wgpu::BindingType::Sampler(wgpu::SamplerBindingType::Filtering),
                ),
            ],
        });
        let bind = device.create_bind_group(&wgpu::BindGroupDescriptor {
            label: Some("fur"),
            layout: &layout,
            entries: &[
                wgpu::BindGroupEntry {
                    binding: 0,
                    resource: scene.as_entire_binding(),
                },
                wgpu::BindGroupEntry {
                    binding: 1,
                    resource: bones.as_entire_binding(),
                },
                wgpu::BindGroupEntry {
                    binding: 2,
                    resource: wgpu::BindingResource::TextureView(&strands),
                },
                wgpu::BindGroupEntry {
                    binding: 3,
                    resource: wgpu::BindingResource::TextureView(&clumps),
                },
                wgpu::BindGroupEntry {
                    binding: 4,
                    resource: wgpu::BindingResource::Sampler(&sampler),
                },
            ],
        });
        let shader = device.create_shader_module(wgpu::include_wgsl!("fur.wgsl"));
        let pipeline_layout = device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor {
            label: Some("fur"),
            bind_group_layouts: &[Some(&layout)],
            immediate_size: 0,
        });
        let skin = [
            wgpu::VertexBufferLayout {
                array_stride: 8,
                step_mode: wgpu::VertexStepMode::Vertex,
                attributes: &wgpu::vertex_attr_array![0 => Sint16x4],
            },
            wgpu::VertexBufferLayout {
                array_stride: 4,
                step_mode: wgpu::VertexStepMode::Vertex,
                attributes: &wgpu::vertex_attr_array![1 => Snorm8x4],
            },
            wgpu::VertexBufferLayout {
                array_stride: 4,
                step_mode: wgpu::VertexStepMode::Vertex,
                attributes: &wgpu::vertex_attr_array![2 => Uint8x4],
            },
        ];
        // The picture stays opaque; only the colours blend.
        let over = wgpu::BlendState {
            color: wgpu::BlendComponent {
                src_factor: wgpu::BlendFactor::SrcAlpha,
                dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha,
                operation: wgpu::BlendOperation::Add,
            },
            alpha: wgpu::BlendComponent {
                src_factor: wgpu::BlendFactor::Zero,
                dst_factor: wgpu::BlendFactor::One,
                operation: wgpu::BlendOperation::Add,
            },
        };
        let pipeline = |name: &str, blend, body: bool| {
            let (vertex, fragment) = (format!("{name}_vs"), format!("{name}_fs"));
            let buffers = skin.clone().map(Some);
            device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
                label: Some(name),
                layout: Some(&pipeline_layout),
                vertex: wgpu::VertexState {
                    module: &shader,
                    entry_point: Some(&vertex),
                    compilation_options: Default::default(),
                    buffers: if body { &buffers } else { &[] },
                },
                primitive: wgpu::PrimitiveState {
                    cull_mode: body.then_some(wgpu::Face::Back),
                    ..Default::default()
                },
                depth_stencil: Some(wgpu::DepthStencilState {
                    format: DEPTH,
                    depth_write_enabled: Some(body),
                    depth_compare: Some(if body {
                        wgpu::CompareFunction::Less
                    } else {
                        wgpu::CompareFunction::Always
                    }),
                    stencil: Default::default(),
                    bias: Default::default(),
                }),
                multisample: wgpu::MultisampleState {
                    count: SAMPLES,
                    ..Default::default()
                },
                fragment: Some(wgpu::FragmentState {
                    module: &shader,
                    entry_point: Some(&fragment),
                    compilation_options: Default::default(),
                    targets: &[Some(wgpu::ColorTargetState {
                        format: COLOUR,
                        blend,
                        write_mask: wgpu::ColorWrites::ALL,
                    })],
                }),
                multiview_mask: None,
                cache: None,
            })
        };
        Self {
            back: pipeline("back", None, false),
            solid: pipeline("solid", None, true),
            shell: pipeline("shell", Some(over), true),
            bind,
            scene,
            bones,
            pos: buffer("fur places", bytemuck::cast_slice(&mesh.pos), vertex),
            nor: buffer("fur normals", bytemuck::cast_slice(&mesh.nor), vertex),
            tag: buffer("fur tags", &mesh.tag, vertex),
            solid_index: buffer("skin", bytemuck::cast_slice(&mesh.solid), index),
            coat_index: buffer("coat", bytemuck::cast_slice(&mesh.coat), index),
            counts: (mesh.solid.len() as u32, mesh.coat.len() as u32),
            bone_count: mesh.bones,
            ear_bones: mesh.ear_bones,
            fold_from: mesh.fold_from,
            target: None,
            texture: None,
            trail: Vec::new(),
            drawn_at: 0.0,
            state: state.clone(),
        }
    }

    /// Makes the texture as large as the place it is shown in.
    fn resize(&mut self, size: u32) {
        if self.target.as_ref().is_some_and(|t| t.size == size) {
            return;
        }
        let device = &self.state.device;
        let view = |format, sample_count, usage| {
            device
                .create_texture(&wgpu::TextureDescriptor {
                    label: Some("Trumbo"),
                    size: wgpu::Extent3d {
                        width: size,
                        height: size,
                        depth_or_array_layers: 1,
                    },
                    mip_level_count: 1,
                    sample_count,
                    dimension: wgpu::TextureDimension::D2,
                    format,
                    usage,
                    view_formats: &[],
                })
                .create_view(&Default::default())
        };
        let drawn = wgpu::TextureUsages::RENDER_ATTACHMENT;
        let shown = view(COLOUR, 1, drawn | wgpu::TextureUsages::TEXTURE_BINDING);
        let mut egui = self.state.renderer.write();
        let filter = wgpu::FilterMode::Linear;
        match self.texture {
            Some(id) => egui.update_egui_texture_from_wgpu_texture(device, &shown, filter, id),
            None => self.texture = Some(egui.register_native_texture(device, &shown, filter)),
        }
        self.target = Some(Target {
            size,
            shown,
            colour: view(COLOUR, SAMPLES, drawn),
            depth: view(DEPTH, SAMPLES, drawn),
        });
    }

    /// Draws him `size` pixels wide; returns the texture to show.
    pub fn draw(&mut self, frame: &Frame, size: u32) -> Option<TextureId> {
        let coat = coat(frame.material)?;
        let numbers = self.bone_count * 12;
        let (matrices, rest) = frame.pose.split_at_checked(numbers)?;
        let (ears, rest) = rest.split_first_chunk::<8>()?;
        let (mood, ten) = rest.split_first_chunk::<4>()?;
        self.resize(size.min(if frame.detailed { 1080 } else { 720 }).max(64));

        let dt = (frame.time - self.drawn_at).clamp(0.0, 0.1);
        self.drawn_at = frame.time;
        if self.trail.len() == numbers {
            let k = 1.0 - (-dt * 9.0).exp();
            for (old, new) in self.trail.iter_mut().zip(matrices) {
                *old += (new - *old) * k;
            }
        } else {
            self.trail = matrices.to_vec();
        }
        let columns: Vec<[f32; 4]> = [matrices, &self.trail]
            .iter()
            .flat_map(|m| m.as_chunks::<3>().0)
            .map(|c| [c[0], c[1], c[2], 0.0])
            .collect();

        let (roots, tips) = colours(ten, frame.material);
        let scale = 2.0 * ZOOM;
        let scene = Scene {
            view: [frame.rotation, TILT, CENTRE, coat.soft],
            frame: [
                scale,
                scale,
                (FLOOR - CENTRE) * TILT.cos(),
                self.bone_count as f32,
            ],
            ground: [0.96, 0.91, 0.835, 1.0],
            shape: [coat.length, coat.density, coat.thickness, coat.taper],
            flow: [coat.clump, coat.curl, coat.lean, f32::from(coat.layers)],
            mood: *mood,
            look: [coat.shine, 0.0, frame.time, coat.glow],
            ears: *ears,
            ear_bones: self.ear_bones,
            roots,
            tips,
        };
        let queue = &self.state.queue;
        queue.write_buffer(&self.scene, 0, bytemuck::bytes_of(&scene));
        queue.write_buffer(&self.bones, 0, bytemuck::cast_slice(&columns));
        queue.write_buffer(
            &self.pos,
            self.fold_from as u64 * 8,
            bytemuck::cast_slice(&frame.fold_pos),
        );
        queue.write_buffer(
            &self.nor,
            self.fold_from as u64 * 4,
            bytemuck::cast_slice(&frame.fold_nor),
        );

        let target = self.target.as_ref()?;
        let mut encoder = self
            .state
            .device
            .create_command_encoder(&Default::default());
        {
            let mut pass = encoder.begin_render_pass(&wgpu::RenderPassDescriptor {
                label: Some("Trumbo"),
                color_attachments: &[Some(wgpu::RenderPassColorAttachment {
                    view: &target.colour,
                    depth_slice: None,
                    resolve_target: Some(&target.shown),
                    ops: wgpu::Operations {
                        load: wgpu::LoadOp::Clear(wgpu::Color::WHITE),
                        store: wgpu::StoreOp::Discard,
                    },
                })],
                depth_stencil_attachment: Some(wgpu::RenderPassDepthStencilAttachment {
                    view: &target.depth,
                    depth_ops: Some(wgpu::Operations {
                        load: wgpu::LoadOp::Clear(1.0),
                        store: wgpu::StoreOp::Discard,
                    }),
                    stencil_ops: None,
                }),
                ..Default::default()
            });
            pass.set_bind_group(0, &self.bind, &[]);
            pass.set_pipeline(&self.back);
            pass.draw(0..3, 0..1);
            for (slot, part) in (0..).zip([&self.pos, &self.nor, &self.tag]) {
                pass.set_vertex_buffer(slot, part.slice(..));
            }
            pass.set_pipeline(&self.solid);
            pass.set_index_buffer(self.solid_index.slice(..), wgpu::IndexFormat::Uint16);
            pass.draw_indexed(0..self.counts.0, 0, 0..1);
            pass.set_pipeline(&self.shell);
            pass.set_index_buffer(self.coat_index.slice(..), wgpu::IndexFormat::Uint16);
            pass.draw_indexed(0..self.counts.1, 0, 0..u32::from(coat.layers));
        }
        queue.submit([encoder.finish()]);
        self.texture
    }
}

impl Drop for Fur {
    fn drop(&mut self) {
        if let Some(id) = &self.texture {
            self.state.renderer.write().free_texture(id);
        }
    }
}

#[derive(Clone, Copy, PartialEq)]
enum Kind {
    /// Distance to the nearest point and its random number: one strand each.
    Strands,
    /// The way to the nearest point and its random number: one lock each.
    Locks,
}

/// A tiling cube of jittered points, the same as `volume` in `fur.js`.
fn cube(size: usize, cells: usize, kind: Kind) -> Vec<u8> {
    let (mut seed, jitter) = if kind == Kind::Strands {
        (7u32, 0.8f32)
    } else {
        (14, 0.9)
    };
    let points: Vec<f32> = (0..cells.pow(3) * 4)
        .map(|_| {
            seed = seed.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
            (f64::from(seed) / 4_294_967_296.0) as f32
        })
        .collect();
    let k = cells as f32 / size as f32;
    let near = |c: usize| [(c + cells - 1) % cells, c, (c + 1) % cells];
    let mut data = Vec::with_capacity(size.pow(3) * 4);
    for i in 0..size.pow(3) {
        let at = [i % size, i / size % size, i / size / size].map(|v| (v as f32 + 0.5) * k);
        let cell = at.map(|v| v as usize);
        let (mut best, mut way, mut id) = (9.0f32, [0.0f32; 3], 0.0);
        for (dz, z) in near(cell[2]).into_iter().enumerate() {
            for (dy, y) in near(cell[1]).into_iter().enumerate() {
                for (dx, x) in near(cell[0]).into_iter().enumerate() {
                    let p = &points[((z * cells + y) * cells + x) * 4..][..4];
                    let axis = |n: usize, d: usize| {
                        cell[n] as f32 + d as f32 - 0.5 + (p[n] - 0.5) * jitter - at[n]
                    };
                    let e = [axis(0, dx), axis(1, dy), axis(2, dz)];
                    let d = e.iter().map(|v| v * v).sum();
                    if d < best {
                        (best, way, id) = (d, e, p[3]);
                    }
                }
            }
        }
        data.extend(match kind {
            Kind::Strands => [(best.sqrt() * 255.0) as u8, (id * 255.0) as u8, 0, 0],
            Kind::Locks => {
                let [x, y, z] = way.map(|v| (127.5 + v * 127.0) as u8);
                [x, y, z, (id * 255.0) as u8]
            }
        });
    }
    data
}

fn volume(state: &RenderState, size: u32, cells: usize, kind: Kind) -> wgpu::TextureView {
    let descriptor = wgpu::TextureDescriptor {
        label: Some("hair"),
        size: wgpu::Extent3d {
            width: size,
            height: size,
            depth_or_array_layers: size,
        },
        mip_level_count: 1,
        sample_count: 1,
        dimension: wgpu::TextureDimension::D3,
        format: wgpu::TextureFormat::Rgba8Unorm,
        usage: wgpu::TextureUsages::TEXTURE_BINDING,
        view_formats: &[],
    };
    let data = cube(size as usize, cells, kind);
    let order = wgpu::util::TextureDataOrder::LayerMajor;
    state
        .device
        .create_texture_with_data(&state.queue, &descriptor, order, &data)
        .create_view(&Default::default())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn strands_are_near_their_points_and_every_material_but_skin_has_a_coat() {
        let data = cube(16, 4, Kind::Strands);
        assert_eq!(data.len(), 16 * 16 * 16 * 4);
        let distances: Vec<u8> = data.iter().step_by(4).copied().collect();
        assert!(distances.iter().any(|d| *d < 60) && distances.iter().any(|d| *d > 120));
        assert!(!has_coat(2) && [0, 1, 4, 6].into_iter().all(has_coat));
    }
}
