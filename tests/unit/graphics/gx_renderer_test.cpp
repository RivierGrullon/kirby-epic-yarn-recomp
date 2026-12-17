// SPDX-License-Identifier: GPL-3.0-only
#include "kirby/graphics/gx_renderer.h"
#include "kirby/graphics/gx_fifo.h"
#include "kirby/graphics/xfb.h"
#include "gfx/readback/copy_layout.hpp"
#ifdef __APPLE__
#include "gfx/readback/readback.hpp"
#endif
#include "gfx/render_worker.hpp"
#include "kirby/app/events.h"
#include "gx/gx.hpp"
#include "gx/fifo.hpp"
#include "gx/texture.hpp"
#include "window.hpp"
#include "webgpu/gpu.hpp"
#include <dolphin/gx.h>
#include <bit>
#include <atomic>
#include <algorithm>
#ifdef __APPLE__
#include <future>
#include <thread>
#endif
#include <iostream>
#include <memory>
#include <stdexcept>
#include <cstring>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_events.h>
#include <tracy/TracyC.h>

namespace {
#ifdef __APPLE__
constexpr auto GraphicsBackend = "Metal";
#else
constexpr auto GraphicsBackend = "Vulkan";
#endif
unsigned checks;
void Check(bool value, const char* reason) { ++checks; if (!value) throw std::runtime_error(reason); }
template<class F> void Throws(F fn, const char* reason) {
    bool threw = false; try { fn(); } catch (const std::runtime_error&) { threw = true; }
    Check(threw, reason);
}
void Cp(Kirby::GxRenderer& renderer, uint8_t reg, uint32_t value) {
    const uint8_t packet[]{8,reg,uint8_t(value >> 24),uint8_t(value >> 16),uint8_t(value >> 8),uint8_t(value)};
    renderer.Feed(packet);
}
void Bp(Kirby::GxRenderer& renderer, uint32_t value) {
    const uint8_t packet[]{0x61,uint8_t(value >> 24),uint8_t(value >> 16),uint8_t(value >> 8),uint8_t(value)};
    renderer.Feed(packet);
}
#ifdef __APPLE__
void ReadbackNotifications() {
    namespace rb = aurora::gfx::readback;
    const auto stream = rb::create_stream();
    const auto sequence = rb::next_sequence(stream);
    auto job = rb::create_job(stream, sequence, rb::JobKind::Copy, {{1, 0, 4}}, 4);
    const std::array<uint8_t, 4> expected{1, 2, 3, 4};
    std::promise<bool> notified;
    auto result = notified.get_future();
    job->onComplete = [&] {
        // Querying the packet here also proves the callback runs outside the
        // stream mutex. Its bytes must be visible before notification.
        const auto packet = rb::latest(stream);
        notified.set_value(packet && packet->sequence == sequence &&
                           std::ranges::equal(packet->payload, expected));
    };
    std::jthread producer([&] { rb::complete_job(*job, expected); });
    Check(result.wait_for(std::chrono::seconds(2)) == std::future_status::ready,
          "readback completion callback publishes without holding the stream mutex");
    Check(result.get(), "readback payload is visible when its completion callback runs");
    producer.join();
    auto stale = rb::create_job(stream, sequence, rb::JobKind::Copy, {{1, 0, 4}}, 4);
    bool staleNotified = false;
    stale->onComplete = [&] { staleNotified = true; };
    rb::complete_job(*stale, expected);
    Check(!staleNotified, "obsolete readbacks do not report successful publication");
    rb::destroy_stream(stream);
    auto destroyed = rb::create_job(stream, sequence + 1, rb::JobKind::Copy, {{1, 0, 4}}, 4);
    destroyed->onComplete = [&] { staleNotified = true; };
    rb::complete_job(*destroyed, expected);
    Check(!staleNotified, "destroyed readback streams do not report successful publication");
}
#endif
// Inspect the retained GPU copy at its actual resolution, before native RAM packing.
std::vector<uint8_t> ReadCopyPixels(const aurora::gfx::TextureHandle& texture) {
    const unsigned rowBytes = texture->size.width * 4;
    const unsigned pitch = (rowBytes + 255) & ~255u;
    const unsigned height = texture->size.height;
    struct Result {
        std::vector<uint8_t> pixels;
        std::atomic_bool complete = false;
        bool success = false;
    };
    auto result = std::make_shared<Result>();
    result->pixels.resize(rowBytes * height);
    aurora::gfx::render_worker::enqueue_work([=] {
        using namespace aurora::webgpu;
        const wgpu::BufferDescriptor descriptor{
            .label = "Scaled copy verification",
            .usage = wgpu::BufferUsage::CopyDst | wgpu::BufferUsage::MapRead,
            .size = uint64_t(pitch) * height,
        };
        auto buffer = g_device.CreateBuffer(&descriptor);
        auto encoder = g_device.CreateCommandEncoder();
        // GX copies are sampleable attachments without CopySrc usage. Present
        // one-to-one into a readable target, using the real presentation shader.
        auto output = create_render_texture(texture->size.width, height, false);
        const wgpu::RenderPassColorAttachment attachment{
            .view = output.view, .loadOp = wgpu::LoadOp::Clear, .storeOp = wgpu::StoreOp::Store,
        };
        const wgpu::RenderPassDescriptor passDescriptor{.colorAttachmentCount = 1, .colorAttachments = &attachment};
        auto pass = encoder.BeginRenderPass(&passDescriptor);
        pass.SetPipeline(presentation_copy_pipeline(false));
        const TextureWithSampler source{texture->texture, texture->sampleTextureView,
                                        texture->size, texture->format, output.sampler};
        pass.SetBindGroup(0, create_copy_bind_group(source));
        pass.SetViewport(0, 0, texture->size.width, height, 0, 1); pass.Draw(3); pass.End();
        const wgpu::TexelCopyTextureInfo from{.texture = output.texture};
        const wgpu::TexelCopyBufferInfo to{
            .layout = {.bytesPerRow = pitch, .rowsPerImage = height}, .buffer = buffer,
        };
        encoder.CopyTextureToBuffer(&from, &to, &texture->size);
        const auto commands = encoder.Finish(); g_queue.Submit(1, &commands);
        buffer.MapAsync(wgpu::MapMode::Read, 0, uint64_t(pitch) * height,
            wgpu::CallbackMode::AllowSpontaneous,
            [=](wgpu::MapAsyncStatus status, wgpu::StringView) {
                if (status == wgpu::MapAsyncStatus::Success) {
                    const auto* data = static_cast<const uint8_t*>(buffer.GetConstMappedRange());
                    if (data) {
                        for (unsigned y = 0; y < height; ++y)
                            std::copy_n(data + y * pitch, rowBytes, result->pixels.begin() + y * rowBytes);
                        result->success = true;
                    }
                    buffer.Unmap();
                }
                result->complete.store(true, std::memory_order_release);
            });
    });
    aurora_wait_for_frame_worker();
    const auto deadline = SDL_GetTicks() + 5000;
    while (!result->complete.load(std::memory_order_acquire) && SDL_GetTicks() < deadline) {
        aurora::gfx::render_worker::enqueue_work([] { aurora::webgpu::g_instance.ProcessEvents(); });
        aurora_wait_for_frame_worker(); SDL_Delay(1);
    }
    Check(result->complete.load(std::memory_order_acquire) && result->success,
          "scaled GPU copy readback completes successfully");
    return std::move(result->pixels);
}
void GpuFxaa() {
    // Exercise the actual final-presentation shaders even with a hidden window.
    Kirby::GxRenderer renderer([](uint32_t,uint32_t) { return std::span<const uint8_t>{}; });
    renderer.OpenWindow(true, true, 1, 1, true);
    Check(aurora::webgpu::fxaa_enabled(), "renderer applies the requested FXAA option");
    constexpr unsigned width=64, height=64, bytes=width*height*4;
    std::vector<uint8_t> source(bytes);
    for (unsigned y=0;y<height;++y) for (unsigned x=0;x<width;++x) {
        const uint8_t value=x+y<63 ? 255 : 0;
        const auto offset=(y*width+x)*4;
        source[offset]=source[offset+1]=source[offset+2]=value; source[offset+3]=255;
    }
    const auto capture = [&](bool fxaa, bool dimmed) {
        struct Result {
            std::vector<uint8_t> pixels=std::vector<uint8_t>(bytes);
            std::atomic_bool complete=false;
            bool success=false;
        };
        auto result=std::make_shared<Result>();
        aurora::gfx::render_worker::enqueue_work([&] {
            using namespace aurora::webgpu;
            set_fxaa(fxaa);
            auto input=create_render_texture(width,height,false);
            auto output=create_render_texture(width,height,false);
            const wgpu::TexelCopyTextureInfo upload{.texture=input.texture};
            const wgpu::TexelCopyBufferLayout layout{.bytesPerRow=width*4,.rowsPerImage=height};
            const wgpu::Extent3D extent{width,height,1};
            g_queue.WriteTexture(&upload,source.data(),source.size(),&layout,&extent);
            const wgpu::BufferDescriptor bufferDescriptor{
                .label="FXAA verification readback",
                .usage=wgpu::BufferUsage::CopyDst | wgpu::BufferUsage::MapRead,
                .size=bytes,
            };
            auto buffer=g_device.CreateBuffer(&bufferDescriptor);
            auto encoder=g_device.CreateCommandEncoder();
            const wgpu::RenderPassColorAttachment attachment{
                .view=output.view,.loadOp=wgpu::LoadOp::Clear,.storeOp=wgpu::StoreOp::Store,
            };
            const wgpu::RenderPassDescriptor passDescriptor{.colorAttachmentCount=1,.colorAttachments=&attachment};
            auto pass=encoder.BeginRenderPass(&passDescriptor);
            pass.SetPipeline(presentation_copy_pipeline(dimmed));
            if (dimmed) { const wgpu::Color blend{.5,.5,.5,1}; pass.SetBlendConstant(&blend); }
            pass.SetBindGroup(0,create_copy_bind_group(input));
            pass.SetViewport(0,0,width,height,0,1); pass.Draw(3); pass.End();
            const wgpu::TexelCopyTextureInfo from{.texture=output.texture};
            const wgpu::TexelCopyBufferInfo to{.layout=layout,.buffer=buffer};
            encoder.CopyTextureToBuffer(&from,&to,&extent);
            const auto commands=encoder.Finish(); g_queue.Submit(1,&commands);
            buffer.MapAsync(wgpu::MapMode::Read,0,bytes,wgpu::CallbackMode::AllowSpontaneous,
                [result,buffer](wgpu::MapAsyncStatus status,wgpu::StringView) {
                    if (status==wgpu::MapAsyncStatus::Success) {
                        const auto* data=static_cast<const uint8_t*>(buffer.GetConstMappedRange(0,bytes));
                        if (data) { std::copy_n(data,bytes,result->pixels.begin()); result->success=true; }
                        buffer.Unmap();
                    }
                    result->complete.store(true,std::memory_order_release);
                });
        });
        aurora_wait_for_frame_worker();
        const auto deadline=SDL_GetTicks()+5000;
        while (!result->complete.load(std::memory_order_acquire) && SDL_GetTicks()<deadline) {
            aurora::gfx::render_worker::enqueue_work([] { aurora::webgpu::g_instance.ProcessEvents(); });
            aurora_wait_for_frame_worker(); SDL_Delay(1);
        }
        Check(result->complete.load(std::memory_order_acquire), "FXAA GPU readback finishes before the deadline");
        Check(result->success,"FXAA GPU readback completes successfully");
        return std::move(result->pixels);
    };
    const auto baseline=capture(false,false);
    Check(baseline==source,"unfiltered presentation preserves the input image");
    const auto filtered=capture(true,false);
    unsigned blended=0;
    for (unsigned y=8;y<56;++y) for (unsigned x=8;x<56;++x) {
        const auto at=(y*width+x)*4;
        if (filtered[at]>4 && filtered[at]<251) ++blended;
        if (x+y<50 || x+y>76)
            Check(filtered[at]==source[at],"FXAA preserves flat areas away from the diagonal");
        Check(filtered[at]==filtered[at+1] && filtered[at]==filtered[at+2] && filtered[at+3]==255,
              "FXAA keeps neutral colors neutral and presentation alpha opaque");
    }
    Check(blended>25,"FXAA produces fractional coverage along a rasterized diagonal");
    Check(capture(false,false)==baseline,"turning FXAA off restores the original presentation");
    const auto dimmed=capture(true,true);
    for (unsigned i=0;i<bytes;i+=4)
        Check(std::abs(int(dimmed[i])*2-int(filtered[i]))<=1 && dimmed[i+3]==255,
              "FXAA preserves the existing presentation brightness operation");
    std::fill(source.begin(),source.end(),128);
    for (unsigned i=3;i<bytes;i+=4) source[i]=255;
    Check(capture(true,false)==source,"FXAA leaves a uniform mid-gray image unchanged, including borders");
    std::cout << checks << " FXAA presentation checks passed; diagonal blend pixels=" << blended << '\n';
}

std::weak_ptr<aurora::gfx::TextureRef> GpuXfb(bool startHidden = false, int resolutionScale = 1,
                                             int msaaSamples = 1, bool waitForTrace = false,
                                             bool largeIndexedArray = false) {
    if (waitForTrace) {
#ifndef TRACY_ENABLE
        throw std::runtime_error("GPU trace test requires TRACY_ENABLE=ON");
#endif
    }
    // Readback-only format: guest GX texture format numbers are unchanged.
    const auto xfbFormat = aurora::gfx::readback::format_info(0x100);
    Check(xfbFormat.has_value() && xfbFormat->tileWidth == 2 && xfbFormat->tileHeight == 1 &&
          aurora::gfx::readback::byte_size(0x100, 640, 480) == 614400,
          "GPU XFB packing uses tightly packed YUYV pairs instead of RGBA8 tiles");
    std::vector<uint8_t> memory(0x1800000, 0xCD);
    unsigned writes = 0;
    auto resolve = [&](uint32_t address, uint32_t size) -> std::span<const uint8_t> {
        if (uint64_t(address) + size > memory.size()) return {};
        return std::span(memory).subspan(address, size);
    };
    Kirby::GxRenderer renderer(resolve, [&](uint32_t address, auto bytes) {
        Check(resolve(address, bytes.size()).size() == bytes.size(), "GPU write respects guest RAM bounds");
        std::memcpy(memory.data() + address, bytes.data(), bytes.size()); ++writes;
    });
    renderer.OpenWindow(startHidden, true, resolutionScale, msaaSamples);
    if (waitForTrace) {
#ifdef TRACY_ENABLE
        std::cout << "Waiting for the local Tracy collector\n" << std::flush;
        const auto deadline = SDL_GetTicks() + 10000;
        while (!TracyCIsConnected && SDL_GetTicks() < deadline) SDL_Delay(10);
        Check(TracyCIsConnected, "Tracy collector connects before GPU readbacks");
#endif
    }
    const auto framebuffer = aurora::window::get_window_size();
    Check(framebuffer.fb_width == 640u * resolutionScale && framebuffer.fb_height == 528u * resolutionScale,
          "internal EFB resolution uses the selected multiplier independently of window size");
    Check(aurora::webgpu::g_graphicsConfig.msaaSamples == unsigned(msaaSamples),
          "render attachments use the selected MSAA sample count");
    int windowWidth = 0, windowHeight = 0;
    Check(SDL_GetWindowSize(aurora_get_window(), &windowWidth, &windowHeight) &&
          windowWidth == 960 && windowHeight == 540,
          "game window starts at 960x540 widescreen");
    float aspect = 0;
    Check(aurora::window::get_present_aspect_ratio(aspect) && aspect == 16.f / 9.f,
          "presentation uses widescreen rather than the guest XFB pixel dimensions");
    const auto wide = aurora::webgpu::calculate_present_viewport_for_aspect(960, 540, aspect);
    const auto standard = aurora::webgpu::calculate_present_viewport_for_aspect(640, 480, aspect);
    const auto ultrawide = aurora::webgpu::calculate_present_viewport_for_aspect(1280, 540, aspect);
    Check(wide.left == 0 && wide.top == 0 && wide.width == 960 && wide.height == 540 &&
          standard.left == 0 && standard.top == 60 && standard.width == 640 && standard.height == 360 &&
          ultrawide.left == 160 && ultrawide.top == 0 && ultrawide.width == 960 && ultrawide.height == 540,
          "presentation fits 16:9, 4:3 and ultrawide windows without distorting or cropping");
    renderer.SetTextureSnapshotReuse(true);
    if (startHidden) {
        int count = 0;
        auto* windows = SDL_GetWindows(&count);
        Check(count == 1 && (SDL_GetWindowFlags(windows[0]) & SDL_WINDOW_HIDDEN),
              "Hidden GPU probe never maps a visible window");
        SDL_free(windows);
    }
    GXInit(nullptr, 0); GXFlush(); aurora::gx::fifo::drain();
    Bp(renderer, 0xFEFFFFFF); Bp(renderer, 0x40000010); Bp(renderer, 0x41000018);
    Bp(renderer, 0x43000000); Bp(renderer, 0x49000000);
    Bp(renderer, 0x4A000000 | (3 << 10) | 31); Bp(renderer, 0x4D000002); Bp(renderer, 0x4E000100);
    // Identity copy filter: center coefficient 64, no adjacent-row contribution.
    Bp(renderer, 0x53000000 | (32 << 12) | (32 << 18)); Bp(renderer, 0x54000000);
    Bp(renderer, 0x4F00FFFF); Bp(renderer, 0x50000000); // clear red after first copy
    Bp(renderer, 0x4B000080); Bp(renderer, 0x52004803);
    Bp(renderer, 0x4F00FF00); Bp(renderer, 0x5000FF00); // clear green after second copy
    Bp(renderer, 0x4B000100); Bp(renderer, 0x52004803);
    Bp(renderer, 0x4B000180); Bp(renderer, 0x52004803);
    Check(aurora::gx::g_gxState.displayCopyTexture->size.width == 32u * resolutionScale &&
          aurora::gx::g_gxState.displayCopyTexture->size.height == 4u * resolutionScale,
          "display copies retain internal resolution instead of downscaling before presentation");
    const std::array<uint8_t,4> black{16,128,16,128}, red{82,90,82,239}, green{144,54,144,34};
    for (unsigned i = 0; i < 256; i += 4) {
        Check(std::equal(black.begin(), black.end(), memory.begin() + 0x1000 + i), "first GPU copy reads initial EFB before the red clear");
        Check(std::equal(red.begin(), red.end(), memory.begin() + 0x2000 + i), "second GPU copy reads previous red EFB clear");
        Check(std::equal(green.begin(), green.end(), memory.begin() + 0x3000 + i), "third GPU copy reads green EFB clear");
    }
    Check(memory[0x1FFF] == 0xCD && memory[0x2100] == 0xCD && memory[0x2FFF] == 0xCD && memory[0x3100] == 0xCD,
          "readback leaves bytes outside the XFB intact");
    Check(writes == 3 && renderer.DisplayCopies() == 3 && renderer.Presentations() == 0,
          "GX copies reach RAM without presenting before VI selection");
    renderer.PollVideo({0x2000,32,4,64,0,1,true});
    renderer.PollVideo({0x2000,32,4,64,0,2,true});
    Check(renderer.Presentations() == 1, "VI can select an older retained XFB without duplicating the submission");
    memory[0x2000] ^= 1;
    Throws([&] { renderer.PollVideo({0x2000,32,4,64,0,3,true}); }, "CPU modifications cannot silently present a stale GPU copy");
    // Exercise an actual primitive: clear-only copies cannot verify drawing.
    float projection[4][4]{{2.f/32,0,0,-1},{0,-2.f/4,0,1},{0,0,-1,0},{0,0,0,1}};
    float identity[3][4]{{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    GXSetProjection(projection, GX_ORTHOGRAPHIC);
    GXLoadPosMtxImm(identity, GX_PNMTX0); GXSetCurrentMtx(GX_PNMTX0);
    GXSetViewport(0,0,32,4,0,1); GXSetScissor(0,0,32,4); GXSetScissorBoxOffset(0,0);
    GXClearVtxDesc(); GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetNumChans(1); GXSetNumTexGens(0); GXSetNumTevStages(1);
    GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, 0, GX_DF_NONE, GX_AF_NONE);
    GXSetChanMatColor(GX_COLOR0A0, {255,0,0,255});
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GXSetCullMode(GX_CULL_NONE); GXSetZMode(GX_FALSE, GX_ALWAYS, GX_TRUE);
    GXSetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_COPY);
    GXSetAlphaCompare(GX_ALWAYS,0,GX_AOP_AND,GX_ALWAYS,0);
    GXSetColorUpdate(GX_TRUE); GXSetAlphaUpdate(GX_TRUE);
    GXFlush();
    aurora::gx::fifo::drain();
    std::vector<uint8_t> quad{0x80,0,4};
    for (float f : {0.f,0.f,0.f, 32.f,0.f,0.f, 32.f,4.f,0.f, 0.f,4.f,0.f}) {
        const auto word=std::bit_cast<uint32_t>(f);
        for (int shift : {24,16,8,0}) quad.push_back(word >> shift);
    }
    renderer.Feed(quad);
    Bp(renderer, 0x4B000080); Bp(renderer, 0x52004803);
    const auto sample = memory.data()+0x1000+2*64+16*2;
    std::cout << "[test] primitive sample YUYV: " << unsigned(sample[0]) << ',' << unsigned(sample[1])
              << ',' << unsigned(sample[2]) << ',' << unsigned(sample[3]) << '\n';
    Check(std::equal(red.begin(), red.end(), sample),
          "direct GX primitive produces red pixels in GPU readback");
    if (largeIndexedArray) {
        // A legal INDEX16 draw can reference a prefix larger than Aurora's old
        // 8 MiB storage arena, even though it only draws four vertices.
        constexpr uint32_t base = 0x100000, stride = 252, firstIndex = 39997;
        const auto positions = [&](float left, float right) {
            const float values[]{left,0,0, right,0,0, right,4,0, left,4,0};
            for (unsigned vertex = 0; vertex < 4; ++vertex)
                for (unsigned component = 0; component < 3; ++component) {
                    const auto word = std::bit_cast<uint32_t>(values[vertex*3+component]);
                    for (unsigned byte = 0; byte < 4; ++byte)
                        memory[base+(firstIndex+vertex)*stride+component*4+byte] = word >> (24-byte*8);
                }
        };
        positions(0,16);
        GXSetVtxDesc(GX_VA_POS, GX_INDEX16);
        GXFlush(); aurora::gx::fifo::drain();
        Cp(renderer, 0xA0, base); Cp(renderer, 0xB0, stride);
        std::vector<uint8_t> indexed{0x80,0,4};
        for (unsigned vertex = 0; vertex < 4; ++vertex) {
            const auto index = firstIndex+vertex;
            indexed.push_back(index >> 8); indexed.push_back(index);
        }
        renderer.Feed(indexed);
        // Keep two different 10 MiB snapshots alive in the same recording
        // frame, as GPU-resident rendering does before the next VI boundary.
        positions(16,32);
        GXSetChanMatColor(GX_COLOR0A0, {0,0,255,255});
        GXFlush(); aurora::gx::fifo::drain();
        renderer.Feed(indexed);
        Bp(renderer, 0x4B000080); Bp(renderer, 0x52004803);
        const std::array<uint8_t,4> indexedBlue{41,239,41,110};
        Check(std::equal(red.begin(), red.end(), memory.begin()+0x1000+2*64+8*2) &&
              std::equal(indexedBlue.begin(), indexedBlue.end(), memory.begin()+0x1000+2*64+24*2),
              "multiple indexed arrays exceeding 8 MiB retain independent GPU snapshots");
        std::cout << checks << " large indexed-array " << GraphicsBackend << " checks passed\n";
        return {};
    }
    // CI4 texture and RGB565 palette come from guest RAM, not native GXTexObj pointers.
    std::fill_n(memory.begin()+0x400, 32, 0x11);
    std::fill_n(memory.begin()+0x500, 32, 0);
    memory[0x503] = 0x1F;
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GXSetNumChans(0); GXSetNumTexGens(1);
    GXSetTexCoordGen(GX_TEXCOORD0,GX_TG_MTX2x4,GX_TG_TEX0,GX_IDENTITY);
    GXSetTevOrder(GX_TEVSTAGE0,GX_TEXCOORD0,GX_TEXMAP0,GX_COLOR_NULL);
    GXSetTevOp(GX_TEVSTAGE0,GX_REPLACE);
    GXFlush(); aurora::gx::fifo::drain();
    Bp(renderer, 0x80000000); Bp(renderer, 0x84000000);
    Bp(renderer, 0x88000000 | (GX_TF_C4 << 20) | (7 << 10) | 7);
    Bp(renderer, 0x94000020); Bp(renderer, 0x98000400);
    Bp(renderer, 0x64000028); Bp(renderer, 0x65000400);
    quad = {0x80,0,4};
    for (float f : {0.f,0.f,0.f,0.f,0.f, 32.f,0.f,0.f,1.f,0.f,
                   32.f,4.f,0.f,1.f,1.f, 0.f,4.f,0.f,0.f,1.f}) {
        const auto word=std::bit_cast<uint32_t>(f);
        for (int shift : {24,16,8,0}) quad.push_back(word >> shift);
    }
    renderer.Feed(quad);
    Bp(renderer, 0x4B000080); Bp(renderer, 0x52004803);
    const std::array<uint8_t,4> blue{41,239,41,110};
    Check(std::equal(blue.begin(),blue.end(),memory.begin()+0x1000+2*64+16*2),
          "guest CI4 texture and uploaded RGB565 palette produce blue pixels");
    renderer.Feed(quad);
    const auto hashesBeforeRepeat=aurora::gx::texture_stats().hashedBytes;
    const auto cacheBeforeRepeat=renderer.TextureCacheStats();
    renderer.Feed(quad);
    Check(renderer.TextureCacheStats().lookups==cacheBeforeRepeat.lookups+1 &&
          renderer.TextureCacheStats().snapshotBytes==cacheBeforeRepeat.snapshotBytes &&
          renderer.TextureCacheStats().keyMisses==cacheBeforeRepeat.keyMisses,
          "unchanged texture lookup adds no snapshot or cache miss");
    Check(aurora::gx::texture_stats().hashedBytes==hashesBeforeRepeat,
          "identical consecutive draws reuse validated texture bindings without hashing again");
    std::fill_n(memory.begin()+0x440,32,0);
    Bp(renderer,0x94000022); renderer.Feed(quad);
    Bp(renderer,0x94000020);
    const auto hashesBeforeRebind=aurora::gx::texture_stats().hashedBytes;
    renderer.Feed(quad);
    Check(aurora::gx::texture_stats().hashedBytes==hashesBeforeRebind,
          "returning to an unchanged texture reuses its content cache identity without hashing again");
    // A display list runs synchronously: the guest cannot edit RAM between its draws.
    std::vector<uint8_t> list = quad;
    list.insert(list.end(),quad.begin(),quad.end());
    list.resize((list.size()+31)&~size_t(31),0);
    std::copy(list.begin(),list.end(),memory.begin()+0x20000);
    const std::array<uint8_t,9> callList{0x40,0,2,0,0,0,0,0,uint8_t(list.size())};
    const auto validationBeforeList=renderer.TextureValidationBytes();
    const auto analysesBeforeList=renderer.ShaderAnalyses();
    renderer.Feed(callList);
    Check(renderer.TextureValidationBytes()-validationBeforeList==64,
          "repeated display-list draws validate texture and palette bytes only once");
    Check(renderer.ShaderAnalyses()-analysesBeforeList==1,
          "unchanged display-list draws derive their shader texture usage only once");
    renderer.SetTextureBatchValidation(false);
    const auto validationWithoutBatch=renderer.TextureValidationBytes();
    renderer.Feed(callList);
    Check(renderer.TextureValidationBytes()-validationWithoutBatch==128,
          "diagnostic baseline validates each display-list draw independently");
    renderer.SetTextureBatchValidation(true);
    renderer.SetShaderAnalysisReuse(false);
    const auto analysesWithoutReuse=renderer.ShaderAnalyses();
    renderer.Feed(callList);
    Check(renderer.ShaderAnalyses()-analysesWithoutReuse==2,
          "diagnostic baseline derives shader texture usage for every draw");
    renderer.SetShaderAnalysisReuse(true);
    auto batchBp = [](std::vector<uint8_t>& batch, uint32_t value) {
        batch.insert(batch.end(),{0x61,uint8_t(value>>24),uint8_t(value>>16),uint8_t(value>>8),uint8_t(value)});
    };
    // Change texture usage inside a single batch: the untextured draw must not
    // hide the new black texture's RAM address from the following textured draw.
    std::vector<uint8_t> shaderBatch;
    batchBp(shaderBatch,0x00000000); // no texture coordinates
    shaderBatch.insert(shaderBatch.end(),quad.begin(),quad.end());
    batchBp(shaderBatch,0x00000001); // restore texture coordinate 0
    batchBp(shaderBatch,0x94000022); // unseen black texture at 0x440
    shaderBatch.insert(shaderBatch.end(),quad.begin(),quad.end());
    batchBp(shaderBatch,0x4B000080); batchBp(shaderBatch,0x52004803);
    const auto analysesBeforeChange=renderer.ShaderAnalyses();
    renderer.Feed(shaderBatch);
    Check(renderer.ShaderAnalyses()-analysesBeforeChange==2,
          "pipeline changes inside a batch refresh shader texture usage");
    Check(std::equal(black.begin(),black.end(),memory.begin()+0x1000+2*64+16*2),
          "newly enabled texture sampling resolves the new RAM source inside the batch");
    Bp(renderer,0x94000020); renderer.Feed(quad);
    // Reload the same TMEM palette from a different RAM source within one batch.
    std::fill_n(memory.begin()+0x540,32,0); memory[0x542]=0xF8;
    auto paletteBatch=quad;
    batchBp(paletteBatch,0x6400002A); batchBp(paletteBatch,0x65000400);
    paletteBatch.insert(paletteBatch.end(),quad.begin(),quad.end());
    batchBp(paletteBatch,0x4B000080); batchBp(paletteBatch,0x52004803);
    renderer.Feed(paletteBatch);
    Check(std::equal(red.begin(),red.end(),memory.begin()+0x1000+2*64+16*2),
          "palette reload inside a batch invalidates an already validated binding");
    Bp(renderer,0x64000028); Bp(renderer,0x65000400);
    // The first copy overwrites CI4 indices with blue YUYV bytes (no index 1).
    // The second draw must therefore become black without returning to the CPU.
    auto writeBatch=quad;
    batchBp(writeBatch,0x4B000020); batchBp(writeBatch,0x52004803);
    writeBatch.insert(writeBatch.end(),quad.begin(),quad.end());
    batchBp(writeBatch,0x4B000080); batchBp(writeBatch,0x52004803);
    renderer.Feed(writeBatch);
    Check(std::equal(black.begin(),black.end(),memory.begin()+0x1000+2*64+16*2),
          "renderer RAM writes inside a batch invalidate texture byte validation");
    std::fill_n(memory.begin()+0x400,32,0x11); renderer.Feed(quad);
    std::fill_n(memory.begin()+0x400,32,0);
    const auto cacheBeforeWrite=renderer.TextureCacheStats();
    renderer.Feed(quad);
    Check(renderer.TextureCacheStats().contentChanges==cacheBeforeWrite.contentChanges+1 &&
          renderer.TextureCacheStats().snapshotBytes==cacheBeforeWrite.snapshotBytes+64,
          "raw CPU edit records a content update and its texture/palette snapshot bytes");
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(black.begin(),black.end(),memory.begin()+0x1000+2*64+16*2),
          "raw CPU texture writes invalidate cached bindings without a BP update");
    std::fill_n(memory.begin()+0x400,32,0x11);
    memory[0x502]=0xF8; memory[0x503]=0;
    Bp(renderer,0x65000400);
    renderer.Feed(quad);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(red.begin(),red.end(),memory.begin()+0x1000+2*64+16*2),
          "palette reload invalidates bindings even when texture indices are unchanged");
    memory[0x502]=0; memory[0x503]=0x1F;
    Bp(renderer,0x65000400);
    // Reproduce the game's XY-only UI vertices, texture matrix and two TEV stages.
    GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XY,GX_F32,0);
    GXLoadTexMtxImm(identity,GX_TEXMTX0,GX_MTX2x4);
    GXSetTexCoordGen(GX_TEXCOORD0,GX_TG_MTX2x4,GX_TG_TEX0,GX_TEXMTX0);
    GXSetNumChans(1); GXSetNumTevStages(2);
    GXSetChanMatColor(GX_COLOR0A0,{255,255,255,255});
    GXSetTevColor(GX_TEVREG0,{0,0,0,0}); GXSetTevColor(GX_TEVREG1,{255,255,255,255});
    GXSetTevColorIn(GX_TEVSTAGE0,GX_CC_C0,GX_CC_C1,GX_CC_TEXC,GX_CC_ZERO);
    GXSetTevAlphaIn(GX_TEVSTAGE0,GX_CA_A0,GX_CA_A1,GX_CA_TEXA,GX_CA_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0,GX_TEV_ADD,GX_TB_ZERO,GX_CS_SCALE_1,GX_FALSE,GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0,GX_TEV_ADD,GX_TB_ZERO,GX_CS_SCALE_1,GX_FALSE,GX_TEVPREV);
    GXSetTevOrder(GX_TEVSTAGE1,GX_TEXCOORD0,GX_TEXMAP_NULL,GX_COLOR0A0);
    GXSetTevColorIn(GX_TEVSTAGE1,GX_CC_ZERO,GX_CC_CPREV,GX_CC_RASC,GX_CC_ZERO);
    GXSetTevAlphaIn(GX_TEVSTAGE1,GX_CA_ZERO,GX_CA_APREV,GX_CA_RASA,GX_CA_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE1,GX_TEV_ADD,GX_TB_ZERO,GX_CS_SCALE_1,GX_TRUE,GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE1,GX_TEV_ADD,GX_TB_ZERO,GX_CS_SCALE_1,GX_TRUE,GX_TEVPREV);
    GXSetBlendMode(GX_BM_BLEND,GX_BL_SRCALPHA,GX_BL_INVSRCALPHA,GX_LO_COPY);
    GXFlush(); aurora::gx::fifo::drain();
    quad={0x80,0,4};
    for(float f : {0.f,0.f,0.f,0.f,32.f,0.f,1.f,0.f,32.f,4.f,1.f,1.f,0.f,4.f,0.f,1.f}) {
        const auto word=std::bit_cast<uint32_t>(f);
        for(int shift : {24,16,8,0}) quad.push_back(word>>shift);
    }
    renderer.Feed(quad);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(blue.begin(),blue.end(),memory.begin()+0x1000+2*64+16*2),
          "XY UI vertices, texture matrix and two-stage TEV blending produce blue pixels");
    float uiProjection[4][4]{{0.107142858f,0,0,0},{0,0.190476194f,0,0},
                             {0,0,-0.000166666941f,-1.00000167f},{0,0,0,1}};
    float uiModel[3][4]{{0.0218749978f,0,0,0},{0,0.021874994f,0,0},{0,0,0.999999881f,-2999.99976f}};
    GXSetProjection(uiProjection,GX_ORTHOGRAPHIC); GXLoadPosMtxImm(uiModel,GX_PNMTX0);
    GXFlush(); aurora::gx::fifo::drain();
    std::fill_n(memory.begin()+0x400,32,0); memory[0x400]=0xF0;
    Bp(renderer,0x88000000); Bp(renderer,0x80000190);
    quad={0x80,0,4};
    for(float f : {-500.f,400.f,0.f,0.f,500.f,400.f,1.f,0.f,
                   500.f,-400.f,1.f,1.f,-500.f,-400.f,0.f,1.f}) {
        const auto word=std::bit_cast<uint32_t>(f);
        for(int shift : {24,16,8,0}) quad.push_back(word>>shift);
    }
    renderer.Feed(quad);
    renderer.PollVideo({0x3000,32,4,64,0,4,true});
    GXSetColorUpdate(GX_FALSE); GXSetAlphaUpdate(GX_FALSE);
    GXSetZMode(GX_FALSE,GX_ALWAYS,GX_FALSE);
    GXFlush(); aurora::gx::fifo::drain();
    Bp(renderer,0x4B000080); Bp(renderer,0x52004003);
    const std::array<uint8_t,4> white{235,128,235,128};
    Check(std::equal(white.begin(),white.end(),memory.begin()+0x1000+2*64+16*2),
          "UI model/projection and one-pixel I4 texture produce white pixels");
    GXSetColorUpdate(GX_TRUE); GXSetAlphaUpdate(GX_TRUE);
    GXSetZMode(GX_FALSE,GX_ALWAYS,GX_TRUE);
    GXFlush(); aurora::gx::fifo::drain();
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(white.begin(),white.end(),memory.begin()+0x1000+2*64+16*2),
          "copy without guest clear preserves EFB through the readback boundary");
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(green.begin(),green.end(),memory.begin()+0x1000+2*64+16*2),
          "guest-requested clear still replaces EFB after a preserved host boundary");
    // Mixed 16-bit position and 8-bit UV indices reference interleaved guest data.
    std::copy(quad.begin()+3,quad.end(),memory.begin()+0x600);
    GXSetVtxDesc(GX_VA_POS,GX_INDEX16); GXSetVtxDesc(GX_VA_TEX0,GX_INDEX8);
    GXFlush(); aurora::gx::fifo::drain();
    Cp(renderer,0xA0,0x600); Cp(renderer,0xB0,16);
    Cp(renderer,0xA4,0x608); Cp(renderer,0xB4,16);
    const uint8_t indexed[]{0x80,0,4, 0,0,0, 0,1,1, 0,2,2, 0,3,3};
    renderer.Feed(indexed);
    Check(aurora::gx::g_gxState.arrays[GX_VA_POS].size == 56 &&
          aurora::gx::g_gxState.arrays[GX_VA_TEX0].size == 56,
          "indexed uploads stop at the last referenced element");
    const auto positionRange = aurora::gx::g_gxState.arrays[GX_VA_POS].cachedRange;
    const auto uvRange = aurora::gx::g_gxState.arrays[GX_VA_TEX0].cachedRange;
    Cp(renderer,0xA0,0x600); Cp(renderer,0xA4,0x608);
    renderer.Feed(indexed);
    Check(aurora::gx::g_gxState.arrays[GX_VA_POS].cachedRange.offset == positionRange.offset &&
          aurora::gx::g_gxState.arrays[GX_VA_TEX0].cachedRange.offset == uvRange.offset,
          "unchanged indexed data reuses its existing GPU storage upload");
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(white.begin(),white.end(),memory.begin()+0x1000+2*64+16*2),
          "big-endian mixed index widths produce the textured UI quad");
    // Change positions without changing CP array bases; the next draw must reread RAM.
    const auto outside=std::bit_cast<uint32_t>(60000.f);
    for(unsigned vertex=0;vertex<4;++vertex)
        for(unsigned byte=0;byte<4;++byte) memory[0x600+vertex*16+byte]=outside >> (24-byte*8);
    renderer.Feed(indexed);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(green.begin(),green.end(),memory.begin()+0x1000+2*64+16*2),
          "indexed draws observe guest array changes without CP rebinding");
    // No BP/CP command or host-frame boundary separates these draws. The first
    // uses off-screen positions; the second must upload the restored positions
    // instead of merging its indices into the first draw's old array snapshot.
    renderer.Feed(indexed);
    std::copy(quad.begin()+3,quad.end(),memory.begin()+0x600);
    renderer.Feed(indexed);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(white.begin(),white.end(),memory.begin()+0x1000+2*64+16*2),
          "consecutive draws with changed indexed RAM keep separate GPU array snapshots");
    // EFB -> tiled RGBA8 RAM with padding between tile rows.
    const auto displaysBeforeTexture=renderer.DisplayCopies();
    Bp(renderer,0x49000000); Bp(renderer,0x4A000000 | (7<<10) | 7);
    Bp(renderer,0x4B000040); Bp(renderer,0x4D000006);
    Bp(renderer,0x52000063); // RGBA8 target, no EFB clear, clamp both edges
    for (unsigned tile=0;tile<2;++tile) for (unsigned pixel=0;pixel<16;++pixel) {
        const auto ar=0x800+tile*64+pixel*2;
        Check(memory[ar]==255 && memory[ar+1]==0 && memory[ar+32]==255 && memory[ar+33]==0,
              "texture copy writes green in native tiled AR/GB order");
    }
    Check(memory[0x880]==0xCD && memory[0x8BF]==0xCD && memory[0x940]==0xCD,
          "texture-copy row padding and trailing RAM stay untouched");
    Check(memory[0x8C0]!=0xCD && renderer.TextureCopies()==1 && renderer.DisplayCopies()==displaysBeforeTexture,
          "second tile row uses guest stride and texture copies do not present");
    Check(!aurora::gx::g_gxState.copyTextures.contains(memory.data()+0x800),
          "texture copies leave RAM authoritative for future sampling and CPU writes");
    Bp(renderer,0x4A000000 | (3<<10) | 31); Bp(renderer,0x4D000002);
    // CPU edits to copied RAM must be visible when that texture is sampled later.
    memory[0x800]=255; memory[0x801]=255; memory[0x820]=0; memory[0x821]=0;
    GXSetVtxDesc(GX_VA_POS,GX_DIRECT); GXSetVtxDesc(GX_VA_TEX0,GX_DIRECT);
    GXFlush(); aurora::gx::fifo::drain();
    Bp(renderer,0x80000000); Bp(renderer,0x88000000 | (6<<20) | (7<<10) | 7);
    Bp(renderer,0x94000040);
    const auto uv=std::bit_cast<uint32_t>(0.0625f);
    for(unsigned vertex=0;vertex<4;++vertex) for(unsigned component=0;component<2;++component)
        for(unsigned byte=0;byte<4;++byte) quad[3+vertex*16+8+component*4+byte]=uv>>(24-byte*8);
    renderer.Feed(quad);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(red.begin(),red.end(),memory.begin()+0x1000+2*64+16*2),
          "sampling an EFB copy observes subsequent CPU writes to texture RAM");
    // A packed 1x RGB8 EFB copy can stay on the GPU while RAM remains current.
    Bp(renderer,0x49000000); Bp(renderer,0x4A000000 | (7<<10) | 7);
    Bp(renderer,0x4B000060); Bp(renderer,0x4D000004); Bp(renderer,0x52000063);
    Check(aurora::gx::g_gxState.copyTextures.contains(memory.data()+0xC00),
          "packed RGBA8 copies retain Aurora's GPU texture instead of discarding it");
    const auto retained = aurora::gx::g_gxState.copyTextures.at(memory.data()+0xC00).handle;
    Bp(renderer,0x52000063);
    Check(aurora::gx::g_gxState.copyTextures.at(memory.data()+0xC00).handle == retained,
          "repeated packed copies reuse the render texture allocation");
    Bp(renderer,0x4A000000 | (3<<10) | 31); Bp(renderer,0x4D000002);
    Bp(renderer,0x94000060);
    const auto uploadedBeforeCopySample = aurora::gx::texture_stats().uploadBytes;
    renderer.Feed(quad);
    Check(aurora::gx::texture_stats().uploadBytes == uploadedBeforeCopySample,
          "sampling an unchanged copied texture avoids a RAM-to-GPU upload");
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(green.begin(),green.end(),memory.begin()+0x1000+2*64+16*2),
          "retained GPU copy samples the same green pixels as its RAM representation");
    memory[0xC00]=255; memory[0xC01]=255; memory[0xC20]=0; memory[0xC21]=0;
    renderer.Feed(quad);
    Check(!aurora::gx::g_gxState.copyTextures.contains(memory.data()+0xC00),
          "a CPU write invalidates the retained GPU copy before sampling");
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(red.begin(),red.end(),memory.begin()+0x1000+2*64+16*2),
          "CPU edits to a retained copy reach the displayed pixels without rebinding");
    // Reinterpreting the same bytes as I4 must not reuse the green RGBA8 view.
    Bp(renderer,0x4A000000 | (7<<10) | 7);
    Bp(renderer,0x4B000060); Bp(renderer,0x4D000004); Bp(renderer,0x52000063);
    Bp(renderer,0x88000000);
    renderer.Feed(quad);
    Check(!aurora::gx::g_gxState.copyTextures.contains(memory.data()+0xC00),
          "a changed texture descriptor invalidates the retained GPU view");
    Bp(renderer,0x4A000000 | (3<<10) | 31); Bp(renderer,0x4D000002);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(white.begin(),white.end(),memory.begin()+0x1000+2*64+16*2),
          "an I4 reinterpretation samples copied RAM instead of the original RGBA8 colors");
    // Other EFB precision modes retain the RAM conversion path.
    Bp(renderer,0x4A000000 | (7<<10) | 7); Bp(renderer,0x4D000004);
    Bp(renderer,0x4B000060); Bp(renderer,0x43000002); Bp(renderer,0x52000063);
    Check(!aurora::gx::g_gxState.copyTextures.contains(memory.data()+0xC00),
          "RGB565 EFB copies do not bypass the RAM conversion path");
    Bp(renderer,0x43000000);
    renderer.SetDeferredTextureCopies(true);
    const auto batchStart = renderer.Readbacks();
    const auto snapshotStart = renderer.DeferredSnapshotBytes();
    Bp(renderer,0x4A000000 | (7<<10) | 7); Bp(renderer,0x4D000004);
    Bp(renderer,0x4B000070); Bp(renderer,0x52000063);
    Check(renderer.DeferredSnapshotBytes()-snapshotStart==256,
          "an 8x8 RGBA8 deferred copy captures one shared RAM validation snapshot");
    Check(memory[0xE00] == 0xCD && renderer.Readbacks() == batchStart,
          "deferred texture copy does not wait for a separate GPU readback");
    Bp(renderer,0x88000000 | (6<<20) | (7<<10) | 7); Bp(renderer,0x94000070);
    renderer.Feed(quad);
    Bp(renderer,0x4A000000 | (3<<10) | 31); Bp(renderer,0x4D000002);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(renderer.Readbacks() == batchStart+1,
          "texture and display copies share one GPU readback submission");
    Check(memory[0xE00]==255 && memory[0xE01]==0 && memory[0xE20]==255 && memory[0xE21]==0,
          "batched texture bytes become visible in tiled RAM at the display boundary");
    Check(std::equal(green.begin(),green.end(),memory.begin()+0x1000+2*64+16*2),
          "a deferred texture can be sampled before its RAM readback completes");
    // Distinct copies preserve their colors even though the EFB changes in between.
    Bp(renderer,0x94000040); renderer.Feed(quad); // CPU-edited red source
    Bp(renderer,0x4A000000 | (7<<10) | 7); Bp(renderer,0x4D000004);
    const auto fenceStart = renderer.Readbacks();
    Bp(renderer,0x4B000900); Bp(renderer,0x52000063);
    Bp(renderer,0x94000070); renderer.Feed(quad); // retained green source
    Bp(renderer,0x4B000908); Bp(renderer,0x52000063);
    Bp(renderer,0x45000002);
    Check(renderer.Readbacks()==fenceStart+1,
          "GPU finish completes multiple texture copies in a single readback");
    Check(memory[0x12000]==255 && memory[0x12001]==255 && memory[0x12020]==0 &&
          memory[0x12100]==255 && memory[0x12101]==0 && memory[0x12120]==255,
          "batched copies retain the EFB colors at their own command positions");
    Bp(renderer,0x4B000910); Bp(renderer,0x52000063); // green, pending
    Bp(renderer,0x94000040); renderer.Feed(quad); // draw red before overwriting destination
    const auto overlapStart = renderer.Readbacks();
    Bp(renderer,0x52000063);
    Check(renderer.Readbacks()==overlapStart+1 && memory[0x12201]==0 && memory[0x12220]==255,
          "reusing a pending destination completes its earlier green copy first");
    renderer.SetDeferredTextureCopies(false);
    Check(memory[0x12201]==255 && memory[0x12220]==0,
          "disabling deferred copies completes the later red copy into the same RAM");
    const auto emptyFence = renderer.Readbacks(); renderer.FlushTextureCopies();
    Check(renderer.Readbacks()==emptyFence, "an empty completion fence does not submit GPU work");
    Bp(renderer,0x94000070); renderer.Feed(quad);
    renderer.SetDeferredTextureCopies(true);
    Bp(renderer,0x4B000920); Bp(renderer,0x52000063);
    const auto aliasStart = renderer.Readbacks();
    Bp(renderer,0x88000000); Bp(renderer,0x94000921); // I4 subview of the green GB plane
    renderer.Feed(quad);
    Check(renderer.Readbacks()==aliasStart+1,
          "sampling inside a deferred destination completes the overlapping RAM copy");
    Bp(renderer,0x4A000000 | (3<<10) | 31); Bp(renderer,0x4D000002);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(std::equal(white.begin(),white.end(),memory.begin()+0x1000+2*64+16*2),
          "an aliased texture samples the completed GB bytes instead of old RAM");
    renderer.SetDeferredTextureCopies(false);
    Bp(renderer,0x88000000 | (6<<20) | (7<<10) | 7); Bp(renderer,0x94000070);
    renderer.Feed(quad); // restore green for following copy checks
    renderer.SetDeferredTextureCopies(true);
    Bp(renderer,0x4A000000 | (7<<10) | 7); Bp(renderer,0x4D000004);
    Bp(renderer,0x4B000930); Bp(renderer,0x52000063);
    const auto cacheStart=renderer.Readbacks();
    renderer.FlushTextureCopiesForRange(0x800125E0,32);
    renderer.FlushTextureCopiesForRange(0x80012600,0);
    Check(renderer.Readbacks()==cacheStart,"unrelated or empty CPU cache operations do not force GPU readback");
    renderer.FlushTextureCopiesForRange(0xC0012600,32);
    Check(renderer.Readbacks()==cacheStart+1 && memory[0x12600]==255 && memory[0x12620]==255,
          "CPU cache maintenance on an uncached alias completes the overlapping GPU copy");
    renderer.SetDeferredTextureCopies(false);
    renderer.SetGpuResidentTextureCopies(true);
    Bp(renderer,0x4B000940); Bp(renderer,0x52000063);
    const auto residentStart=renderer.Readbacks();
    Bp(renderer,0x45000002); Bp(renderer,0x48000017);
    Check(renderer.Readbacks()==residentStart && memory[0x12800]==0xCD,
          "resident copies do not download RAM at GPU finish or token commands");
    Bp(renderer,0x94000940); renderer.Feed(quad);
    Bp(renderer,0x4A000000 | (3<<10) | 31); Bp(renderer,0x4D000002);
    Bp(renderer,0x4B000080); Bp(renderer,0x52004803);
    Check(renderer.Readbacks()==residentStart+1 && memory[0x12800]==0xCD &&
          std::equal(green.begin(),green.end(),memory.begin()+0x1000+2*64+16*2),
          "display sampling uses resident GPU pixels with only the display readback");
    renderer.FlushTextureCopiesForRange(0x80012800,32);
    Check(renderer.Readbacks()==residentStart+2 && memory[0x12800]==255 && memory[0x12820]==255,
          "CPU invalidation downloads the resident copy on demand");
    Bp(renderer,0x94000070); renderer.Feed(quad);
    Bp(renderer,0x4A000000 | (7<<10) | 7); Bp(renderer,0x4D000004);
    Bp(renderer,0x4B000940); Bp(renderer,0x52000063);
    std::fill_n(memory.begin()+0x12800,256,0x3A);
    const auto writebackStart=renderer.Readbacks();
    renderer.WritebackTextureCopiesForRange(0xC0012800,256);
    Check(renderer.Readbacks()==writebackStart && memory[0x12800]==0x3A &&
          !aurora::gx::g_gxState.copyTextures.contains(memory.data()+0x12800),
          "full CPU writeback replaces a resident copy without downloading obsolete pixels");
    Bp(renderer,0x4B000950); Bp(renderer,0x52000063);
    std::fill_n(memory.begin()+0x12A00,32,0x1C);
    const auto beforePartialSnapshot=renderer.DeferredSnapshotBytes();
    renderer.WritebackTextureCopiesForRange(0x80012A00,32);
    Check(renderer.DeferredSnapshotBytes()-beforePartialSnapshot==256,
          "partial CPU writeback detaches the validation snapshot before updating expected bytes");
    Check(memory[0x12A00]==0x1C && memory[0x12A1F]==0x1C && memory[0x12A20]==255 && memory[0x12A21]==0,
          "partial CPU writeback preserves CPU cache-line bytes and materializes the remaining GPU bytes");
    renderer.SetDeferredSnapshotSharing(false);
    const auto separateSnapshotStart=renderer.DeferredSnapshotBytes();
    Bp(renderer,0x4B000958); Bp(renderer,0x52000063);
    Check(renderer.DeferredSnapshotBytes()-separateSnapshotStart==512,
          "diagnostic baseline captures separate validation and completion snapshots");
    renderer.SetDeferredSnapshotSharing(true);
    const auto replacementStart=renderer.Readbacks();
    Bp(renderer,0x94000040); renderer.Feed(quad);
    Bp(renderer,0x52000063);
    Check(renderer.Readbacks()==replacementStart,"a full GPU overwrite replaces an unobserved resident copy");
    renderer.FlushTextureCopiesForRange(0x80012B00,256);
    Check(memory[0x12B00]==255 && memory[0x12B01]==255 && memory[0x12B20]==0,
          "invalidation after GPU overwrite returns the latest red copy");
    renderer.SetGpuResidentTextureCopies(false);
    Bp(renderer,0x94000070); renderer.Feed(quad);
    Bp(renderer,0x49000000); Bp(renderer,0x4A000000 | (7<<10) | 7);
    Bp(renderer,0x4B000050); Bp(renderer,0x4D000002); Bp(renderer,0x52000263);
    Check(memory[0xA00]==255 && memory[0xA01]==0 && memory[0xA20]==255 && memory[0xA21]==0,
          "half-scale EFB copy preserves the expected source color");
    Bp(renderer,0x43000003); Bp(renderer,0x4A000000 | (3<<10) | 3);
    Bp(renderer,0x4B000058); Bp(renderer,0x52000063);
    Check(std::all_of(memory.begin()+0xB00,memory.begin()+0xB40,[](uint8_t v){return v==255;}),
          "far depth copies pack Z24X8 into tiled guest RAM");
    if (startHidden) {
        // More frames than the swapchain can retain: two submissions alone do
        // not expose a wait for a compositor that cannot display this window.
        const auto before = renderer.Presentations();
        Bp(renderer,0x43000000); Bp(renderer,0x49000000);
        Bp(renderer,0x4A000000 | (3<<10) | 31); Bp(renderer,0x4B000180);
        for (unsigned i = 0; i < 16; ++i) {
            SDL_Delay(30); // Replenish display admission instead of dropping fast test frames.
            Bp(renderer,0x52004003);
            renderer.PollVideo({0x3000,32,4,64,0,5+i,true});
            Check(renderer.Presentations() == before+i+1, "Hidden VI frames keep advancing");
            std::cout << "[test] hidden VI frame " << i+1 << std::endl;
        }
    }
    Bp(renderer,0x43000000); Bp(renderer,0x4A000000 | (3<<10) | 31);
    Bp(renderer,0x4D000002);
    Bp(renderer,0x4B000180); Bp(renderer,0x52004003);
    Check(std::string_view(SDL_GetWindowTitle(aurora_get_window())).find(" FPS") != std::string_view::npos,
          "native game window exposes the renderer presentation rate");
    // Compare varied GPU colors against the independently retained CPU encoder.
    // Odd heights and multiple rows expose row/tile-boundary mistakes; adjacent
    // unlike colors expose incorrect chroma averaging and rounding.
    GXSetProjection(projection,GX_ORTHOGRAPHIC); GXLoadPosMtxImm(identity,GX_PNMTX0);
    GXSetViewport(0,0,32,4,0,1); GXSetScissor(0,0,32,4);
    GXSetNumChans(0); GXSetNumTevStages(1);
    GXSetTevOrder(GX_TEVSTAGE0,GX_TEXCOORD0,GX_TEXMAP0,GX_COLOR_NULL);
    GXSetTevOp(GX_TEVSTAGE0,GX_REPLACE);
    GXSetBlendMode(GX_BM_NONE,GX_BL_ONE,GX_BL_ZERO,GX_LO_COPY);
    GXFlush(); aurora::gx::fifo::drain();
    uint32_t random = 0x12345678;
    for (unsigned tile=0;tile<8;++tile) for (unsigned pixel=0;pixel<16;++pixel) {
        const auto at=0x20000+tile*64+pixel*2;
        auto next = [&] { random=random*1664525u+1013904223u; return uint8_t(random>>24); };
        memory[at]=255; memory[at+1]=next(); memory[at+32]=next(); memory[at+33]=next();
    }
    Bp(renderer,0x80000000); Bp(renderer,0x84000000);
    Bp(renderer,0x88000000 | (6<<20) | (3<<10) | 31); Bp(renderer,0x94001000);
    quad={0x80,0,4};
    for (float f : {0.f,0.f,0.f,0.f,32.f,0.f,1.f,0.f,
                   32.f,4.f,1.f,1.f,0.f,4.f,0.f,1.f}) {
        const auto word=std::bit_cast<uint32_t>(f);
        for (int shift : {24,16,8,0}) quad.push_back(word>>shift);
    }
    renderer.Feed(quad);
    for (const unsigned width : {16u,32u}) for (const unsigned height : {1u,3u,4u,7u}) {
        Bp(renderer,0x4A000000 | ((height-1)<<10) | (width-1));
        Bp(renderer,0x4D000000 | width/2); // RGBA8 tile row: width*16 bytes
        Bp(renderer,0x4B001800); Bp(renderer,0x52000063);
        const auto rgba=std::span(memory).subspan(0x30000,width*16*((height+3)/4));
        const Kirby::XfbCopy copy{0x40000,width,height,width*2,width*height*2};
        const auto expected=Kirby::EncodeXfb(copy,rgba);
        std::fill_n(memory.begin()+copy.address,32*7*2+1,0xCD);
        Bp(renderer,0x4D000000 | width/16);
        Bp(renderer,0x4B002000); Bp(renderer,0x52004003);
        Check(std::equal(expected.begin(),expected.end(),memory.begin()+copy.address),
              "GPU YUYV bytes match the CPU oracle for varied adjacent colors and partial tile rows");
        Check(memory[copy.address+copy.bytes]==0xCD,
              "GPU YUYV readback does not write beyond the requested rows");
    }
    const std::vector<uint8_t> displayOracle(memory.begin()+0x40000,memory.begin()+0x40000+448);
    renderer.SetGpuResidentDisplayCopies(true);
    const auto directStart=renderer.Readbacks(), directPresent=renderer.Presentations();
    Bp(renderer,0x4B000A00); Bp(renderer,0x52004003);
    Check(renderer.Readbacks()==directStart && memory[0x14000]==0xCD,
          "resident display copies leave RAM untouched and avoid immediate readback");
    renderer.PollVideo({0x14000,32,7,64,0,200,true});
    Check(renderer.Presentations()==directPresent+1 && renderer.Readbacks()==directStart,
          "VI submits the selected GPU image without downloading its XFB");
    renderer.FlushTextureCopiesForRange(0xC0014000,32);
    Check(renderer.Readbacks()==directStart+1 &&
          std::equal(displayOracle.begin(),displayOracle.end(),memory.begin()+0x14000),
          "CPU invalidation materializes the selected XFB in verified YUYV layout");
    Bp(renderer,0x4F00FFFF); Bp(renderer,0x50000000); // clear red after this copy
    Bp(renderer,0x52004803);
    Bp(renderer,0x4B000A20); Bp(renderer,0x52004003);
    renderer.FlushTextureCopiesForRange(0x80014000,0x800);
    Check(std::equal(displayOracle.begin(),displayOracle.end(),memory.begin()+0x14000) &&
          std::equal(red.begin(),red.end(),memory.begin()+0x14400),
          "two resident display destinations preserve their own pre-clear and post-clear pixels");
    const auto overwriteStart=renderer.Readbacks();
    Bp(renderer,0x52004003);
#ifdef __APPLE__
    const auto retainedDisplay = aurora::gx::g_gxState.displayCopyTexture;
#endif
    Bp(renderer,0x52004003);
#ifdef __APPLE__
    Check(retainedDisplay == aurora::gx::g_gxState.displayCopyTexture,
          "Metal reuses the display texture on repeated copies to the same resident XFB");
#endif
    Check(renderer.Readbacks()==overwriteStart,"replacing the same full resident XFB does not download obsolete frames");
    renderer.FlushTextureCopiesForRange(0x14400,0);
    renderer.FlushTextureCopiesForRange(0x18000,32);
    Check(renderer.Readbacks()==overwriteStart,"zero-length and unrelated cache invalidations leave resident XFBs on the GPU");
    renderer.SetGpuResidentDisplayCopies(false);
    Check(renderer.Readbacks()==overwriteStart+1 && std::equal(red.begin(),red.end(),memory.begin()+0x14400),
          "disabling resident presentation materializes the latest pending XFB");
    renderer.SetGpuResidentDisplayCopies(true);
    Bp(renderer,0x52004003);
    const auto displayOverlapStart=renderer.Readbacks();
    Bp(renderer,0x4B000A21); Bp(renderer,0x52004003);
    Check(renderer.Readbacks()==displayOverlapStart+2 && std::equal(red.begin(),red.end(),memory.begin()+0x14420),
          "partially overlapping display destinations materialize the old image and use the synchronous fallback");
    Bp(renderer,0x4B000B00); Bp(renderer,0x52004003);
    const auto beforeCpuWrite=memory[0x16000];
    memory[0x16000]^=1;
    Throws([&] { renderer.FlushTextureCopiesForRange(0x16000,32); },
           "unannounced CPU writes to a resident display copy fail before overwriting RAM");
    memory[0x16000]=beforeCpuWrite;
    renderer.FlushTextureCopiesForRange(0xFFFFFFF0,32);
    Check(std::equal(red.begin(),red.end(),memory.begin()+0x16000),
          "cache invalidation crossing a PPC alias boundary materializes pending display copies");
    renderer.SetGpuResidentDisplayCopies(false);
    // A slanted untextured triangle must gain fractional edge coverage from
    // MSAA. Uniform-color rectangles alone cannot establish antialiasing.
    Bp(renderer,0x43000000); Bp(renderer,0x49000000);
    Bp(renderer,0x4A000000 | (31<<10) | 31); Bp(renderer,0x4D000002);
    Bp(renderer,0x4F00FF00); Bp(renderer,0x50000000); Bp(renderer,0x51FFFFFF);
    Bp(renderer,0x4B002800); Bp(renderer,0x52004803); // black, far-depth clear
    projection[1][1] = -2.f/32;
    GXSetProjection(projection,GX_ORTHOGRAPHIC);
    GXSetViewport(0,0,32,32,0,1); GXSetScissor(0,0,32,32);
    GXClearVtxDesc(); GXSetVtxDesc(GX_VA_POS,GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XYZ,GX_F32,0);
    GXSetNumChans(1); GXSetNumTexGens(0); GXSetNumTevStages(1);
    GXSetChanCtrl(GX_COLOR0A0,GX_FALSE,GX_SRC_REG,GX_SRC_REG,0,GX_DF_NONE,GX_AF_NONE);
    GXSetChanMatColor(GX_COLOR0A0,{255,255,255,255});
    GXSetTevOrder(GX_TEVSTAGE0,GX_TEXCOORD_NULL,GX_TEXMAP_NULL,GX_COLOR0A0);
    GXSetTevOp(GX_TEVSTAGE0,GX_PASSCLR);
    GXSetZMode(GX_FALSE,GX_ALWAYS,GX_FALSE); GXPokeAlphaRead(GX_READ_FF);
    GXFlush(); aurora::gx::fifo::drain();
    std::vector<uint8_t> triangle{0x90,0,3};
    for (float f : {.25f,.25f,0.f, 31.25f,.25f,0.f, .25f,31.25f,0.f}) {
        const auto word=std::bit_cast<uint32_t>(f);
        for (int shift : {24,16,8,0}) triangle.push_back(word>>shift);
    }
    renderer.Feed(triangle);
    const auto peekStream = AuroraReadbackCreateStream();
    const AuroraReadbackPeekRequest peeks[]{
        {0,AURORA_READBACK_PEEK_ARGB,4,4}, {1,AURORA_READBACK_PEEK_Z,4,4}};
    Check(AuroraReadbackCapturePeeks(peekStream,peeks,2),"EFB peeks are accepted with MSAA and scaling");
    GXFlush(); aurora::gx::fifo::drain();
    Bp(renderer,0x52004003); // submit both the peek and display-copy readback
    uint32_t color=0, depth=0;
    AuroraReadbackDest peekResults[]{{0,&color,4,GX_FALSE},{1,&depth,4,GX_FALSE}};
    const auto peekDeadline=SDL_GetTicks()+5000;
    while (!AuroraReadbackGet(peekStream,peekResults,2) && SDL_GetTicks()<peekDeadline) {
        aurora::gfx::render_worker::enqueue_work([] { aurora::webgpu::g_instance.ProcessEvents(); });
        aurora_wait_for_frame_worker(); SDL_Delay(1);
    }
    Check(peekResults[0].found && peekResults[1].found && color==0xFFFFFFFF && depth==0xFFFFFF,
          "scaled/MSAA EFB gather resolves white color and reads far depth from sample zero");
    AuroraReadbackDestroyStream(peekStream);
    unsigned partial=0, whitePixels=0, blackPixels=0;
    for (unsigned i=0;i<32*32;++i) {
        const auto y=memory[0x50000+i*2];
        partial += y>20 && y<230;
        whitePixels += y>=230; blackPixels += y<=20;
    }
    Check(whitePixels>100 && blackPixels>100,"slanted triangle has both filled and uncovered pixels");
    if (resolutionScale==1)
        Check(msaaSamples==4 ? partial>20 : partial==0,
              "4x MSAA smooths polygon edges while the native non-MSAA baseline stays binary");
    std::cout << "[test] triangle edge pixels=" << partial << "; scale=" << resolutionScale
              << "; samples=" << msaaSamples << '\n';
    // A one-render-pixel white line must not acquire ghost lines one *native*
    // pixel away at higher resolutions. Exercise nonidentity BP filter taps;
    // uniform colors and copy dimensions alone cannot detect this regression.
    GXSetZMode(GX_FALSE,GX_ALWAYS,GX_TRUE);
    GXFlush(); aurora::gx::fifo::drain();
    Bp(renderer,0x52004803); // clear to black after the triangle
    const float lineBottom = 16.f + 1.f / resolutionScale;
    std::vector<uint8_t> line{0x80,0,4};
    for (float f : {0.f,16.f,0.f, 32.f,16.f,0.f, 32.f,lineBottom,0.f, 0.f,lineBottom,0.f}) {
        const auto word = std::bit_cast<uint32_t>(f);
        for (int shift : {24,16,8,0}) line.push_back(word >> shift);
    }
    renderer.Feed(line);
    Bp(renderer,0x53000000 | 16 | (32<<12)); Bp(renderer,0x54000000 | (16<<6));
    Bp(renderer,0x52004003);
    const auto checkFilter = [&](const aurora::gfx::TextureHandle& texture) {
        const auto pixels = ReadCopyPixels(texture);
        const unsigned width = 32 * resolutionScale, center = 16 * resolutionScale;
        Check(texture->size.width == width && texture->size.height == width,
              "filtered copy retains the requested internal resolution");
        std::cout << "[test] filtered line rows:";
        for (unsigned y = 0; y < width; ++y) {
            const auto value = pixels[(y * width + width / 2) * 4];
            if (value) std::cout << ' ' << y << '=' << unsigned(value);
        }
        std::cout << '\n';
        for (unsigned y = 0; y < width; ++y) {
            const auto at = (y * width + width / 2) * 4;
            const int expected = y == center ? 127 : (y + 1 == center || y == center + 1) ? 63 : 0;
            Check(std::abs(int(pixels[at]) - expected) <= 1,
                  "copy filter spreads a thin line only to adjacent render pixels, at every scale");
            Check(pixels[at] == pixels[at+1] && pixels[at] == pixels[at+2] && pixels[at+3] == 255,
                  "scaled copy filtering preserves neutral color and opaque alpha");
        }
    };
    checkFilter(aurora::gx::g_gxState.displayCopyTexture);
    Bp(renderer,0x4B003000); Bp(renderer,0x4D000010); Bp(renderer,0x52000063);
    checkFilter(aurora::gx::g_gxState.copyTextures.at(memory.data()+0x60000).handle);
    Bp(renderer,0x53000000 | (32<<12) | (32<<18)); Bp(renderer,0x54000000);
    Bp(renderer,0x4D000002);
    const auto writesBeforeInvalid = writes;
    Bp(renderer, 0x4B800000);
    Throws([&] { Bp(renderer, 0x52004803); }, "unmapped XFB stops before GPU submission or memory write");
    Check(writes == writesBeforeInvalid, "invalid destination does not write RAM");
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    Check(SDL_PushEvent(&quit), "Quit event enters the real SDL queue");
    bool exited = false;
    try { renderer.PollVideo({0x3000,32,4,64,0,100,true}); }
    catch (const Kirby::ExitRequested&) { exited = true; }
    Check(exited, "Native video loop propagates an SDL quit request");
    Check(aurora::gx::g_gxState.displayCopyTexture && aurora::gx::g_emptyTextureBindGroup,
          "The final presentation owns a display texture and GX fallback bindings");
    std::cout << checks << " " << GraphicsBackend << " XFB checks passed (synthetic colors, not a game frame)\n";
    return aurora::gx::g_gxState.displayCopyTexture;
}
}
int main(int argc, char** argv) {
    try {
#ifdef __APPLE__
        ReadbackNotifications();
#endif
        if (argc == 2 && std::string_view(argv[1]) == "--gpu-fxaa") { GpuFxaa(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--gpu-xfb") { GpuXfb(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--gpu-xfb-hidden") {
            const auto lastDisplayTexture = GpuXfb(true);
            Check(lastDisplayTexture.expired(), "Renderer shutdown releases the last presented display texture");
            Check(!aurora::gx::g_emptyTextureBindGroup, "Renderer shutdown releases GX fallback bindings");
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--gpu-storage-hidden") { GpuXfb(true, 1, 1, false, true); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--gpu-trace-hidden") { GpuXfb(true, 1, 1, true); return 0; }
        if (argc == 4 && std::string_view(argv[1]) == "--gpu-quality") {
            GpuXfb(true, std::stoi(argv[2]), std::stoi(argv[3])); return 0;
        }
        if (argc != 1) throw std::runtime_error("Unknown renderer test option");
        using namespace aurora::gx;
        std::vector<uint8_t> memory(0x1800000);
        auto resolve = [&](uint32_t address, uint32_t size) -> std::span<const uint8_t> {
            if (uint64_t(address) + size > memory.size()) return {};
            return std::span(memory).subspan(address, size);
        };
        Kirby::GxRenderer renderer(resolve);
        Cp(renderer, 0x50, 1 << 9);
        Cp(renderer, 0x70, 1 | (GX_F32 << 1));
        Check(g_gxState.vtxDesc[GX_VA_POS] == GX_DIRECT && g_gxState.vtxFmts[0].attrs[GX_VA_POS].type == GX_F32,
              "real Aurora CP decoder receives vertex descriptors and formats");
        Cp(renderer, 0xA0, 0x80000100); Cp(renderer, 0xB0, 12);
        const auto& array = g_gxState.arrays[GX_VA_POS];
        Check(array.data == memory.data() + 0x100 && array.size == memory.size() - 0x100 && !array.le && array.stride == 12,
              "guest array address becomes a bounded big-endian host view");
        Bp(renderer, 0x41001234); Bp(renderer, 0xFE0000FF); Bp(renderer, 0x4100ABCD);
        Check(g_gxState.bpRegCache[0x41] == 0x410012CD && g_gxState.bpRegCache[0xFE] == 0xFFFFFF,
              "Aurora applies one-shot BP write mask");
        const uint8_t xf[]{0x10,0,0,0,0,0x3F,0x80,0,0};
        renderer.Feed(xf);
        Check(g_gxState.pnMtx[0].pos.m0.x() == 1.0f, "direct XF words use guest endianness");
        memory[0x204] = 0x40;
        Cp(renderer, 0xAC, 0x200); Cp(renderer, 0xBC, 4);
        const uint8_t indexed[]{0x20,0,1,0,0}; renderer.Feed(indexed);
        Check(g_gxState.pnMtx[0].pos.m0.x() == 2.0f, "indexed XF resolves guest matrix array");
        Kirby::Pixels() = Kirby::PixelEngine{};
        Kirby::Pixels().Write16(0xCC00100A, 3);
        Bp(renderer, 0x48001234); Bp(renderer, 0x45000002);
        uint16_t token = 0;
        Check(Kirby::Pixels().Read16(0xCC00100E, token) && token == 0x1234 &&
              Kirby::Pixels().TokenInterrupt() && Kirby::Pixels().FinishInterrupt(), "completed register stream signals PE events");
        const uint8_t invalidate[]{0x48}; renderer.Feed(invalidate);
        Check(renderer.Stream().PendingBytes() == 0 && renderer.RegisterWrites() == 13, "register packets consumed without leaving partial bytes");
        Bp(renderer, 0x64000008); Bp(renderer, 0x65000400);
        Check((g_gxState.bpRegCache[0x65] & 0xFFFFFF)==0x400,
              "palette upload commits a bounded 32-byte TMEM copy");
        Kirby::GxRenderer badPalette(resolve);
        Bp(badPalette, 0x64FFFFFF);
        Throws([&] { Bp(badPalette, 0x65000400); }, "palette source outside guest RAM is rejected");
        Kirby::GxRenderer overflowPalette(resolve);
        Bp(overflowPalette, 0x64000000);
        Throws([&] { Bp(overflowPalette, 0x650007FF | (32 << 10)); }, "palette upload beyond TMEM is rejected");
        Kirby::GxRenderer headlessDraw(resolve);
        const uint8_t triangle[39]{0x90,0,3};
        Throws([&] { headlessDraw.Feed(triangle); }, "draw requires initialized GPU before processing");
        Kirby::GxRenderer badArray(resolve);
        Throws([&] { Cp(badArray, 0xA0, 0x0C000000); }, "MMIO address cannot become a host array pointer");
        Kirby::GxRenderer scissor(resolve);
        Throws([&] { Bp(scissor, 0x20000000); }, "headless scissor stops before dereferencing uninitialized render target");
        Kirby::GxRenderer viewport(resolve);
        const uint8_t vp[]{0x10,0,0,0x10,0x1A,0,0,0,0};
        Throws([&] { viewport.Feed(vp); }, "headless viewport requires initialized renderer");
        Kirby::GxRenderer badXf(resolve);
        const uint8_t invalid[]{0x10,0,0,0xFF,0xFF,0,0,0,0};
        Throws([&] { badXf.Feed(invalid); }, "invalid XF destination is not silently discarded");
        Kirby::GxRenderer copy(resolve);
        Throws([&] { Bp(copy, 0x52004000); }, "headless EFB copy requires initialized graphics");
        std::cout << checks << " Aurora register integration checks passed\n";
    } catch (const std::exception& e) { std::cerr << "check " << checks << ": " << e.what() << '\n'; return 1; }
}
