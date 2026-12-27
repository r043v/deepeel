"""Instrument a disposable Vulkan-enabled PC export before rebuilding."""
from pathlib import Path

def change(name, old, new):
    path = Path(name)
    src = path.read_text()
    assert src.count(old) == 1, old
    path.write_text(src.replace(old, new))

vk = 'video/m0_vk.c'
change(vk,'struct M0Vk {','''struct M0Vk {
    VkQueryPool times;
    double period;''')
change(vk,'    vkCmdBindPipeline(v->command, VK_PIPELINE_BIND_POINT_COMPUTE, v->pipeline);','''    if (!v->times) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(v->physical, &props);
        v->period = props.limits.timestampPeriod;
        VkQueryPoolCreateInfo info = { .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2 };
        if (vkCreateQueryPool(v->device, &info, NULL, &v->times)) abort();
    }
    vkCmdResetQueryPool(v->command, v->times, 0, 2);
    vkCmdWriteTimestamp(v->command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, v->times, 0);
    vkCmdBindPipeline(v->command, VK_PIPELINE_BIND_POINT_COMPUTE, v->pipeline);''')
change(vk,'    return vkEndCommandBuffer','''    if (v->times && !getenv("CHECK")) vkCmdWriteTimestamp(v->command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, v->times, 1);
    return vkEndCommandBuffer''')
change(vk,'        vkDestroyDevice(v->device, NULL);','''        vkDestroyQueryPool(v->device, v->times, NULL);
        vkDestroyDevice(v->device, NULL);''')
with open(vk,'a') as out:
    out.write("""
double gpu_ns(M0Vk *v) {
    uint64_t ticks[2];
    if (!wait_idle(v) || vkGetQueryPoolResults(v->device, v->times, 0, 2,
        sizeof ticks, ticks, 8, VK_QUERY_RESULT_64_BIT)) abort();
    return (ticks[1] - ticks[0]) * v->period;
}
""")
play = 'gba/runtime/gba_play.c'
change(play,'static GbaBus *machine;', '''#include <time.h>
extern double gpu_ns(M0Vk *);
static double ns(clockid_t id) {
    struct timespec t;
    clock_gettime(id, &t);
    return t.tv_sec * 1e9 + t.tv_nsec;
}
static GbaBus *machine;''')
change(play,'        pc_frontend_poll(&pc, 1);','''        double start = ns(CLOCK_MONOTONIC), cpu = ns(CLOCK_THREAD_CPUTIME_ID);
        pc_frontend_poll(&pc, 1);''')
change(play,'        gba_keys(g, keys);','''        if (frame >= movie_size / 2) keys = 0;
        gba_keys(g, keys);''')
change(play,'        gba_run_frame(g);','''        gba_run_frame(g);
        if (getenv("CHECK")) {
            fwrite(g->cpu.r, sizeof g->cpu.r, 1, stdout);
            fwrite(&g->cpu.cpsr, sizeof g->cpu.cpsr, 1, stdout);
            fwrite(&g->steps, sizeof g->steps, 1, stdout);
            fwrite(&g->pending, sizeof g->pending, 1, stdout);
            fwrite(&g->irq_at, sizeof g->irq_at, 1, stdout);
            fwrite(g->dma, sizeof g->dma, 1, stdout);
            fwrite(g->audio.out, sizeof *g->audio.out, g->audio.count, stdout);
            fwrite(g->pixels, sizeof g->pixels, 1, stdout);
        }
        double prep = ns(CLOCK_THREAD_CPUTIME_ID);
        unsigned bytes = 0;''')
change(play,'            if (ready &&','''            if (ready) bytes = ready->used + (ready->end-ready->first)*ready->reg_words*4;
            if (ready &&''')
change(play,'        due += tick;',r'''        if (video && !strcmp(video,"vulkan") && !on_gpu) abort();
        double wait = ns(CLOCK_MONOTONIC), before = ns(CLOCK_THREAD_CPUTIME_ID);
        double gpu = on_gpu && !getenv("CHECK") ? gpu_ns(pc.vk) : 0;
        double end = ns(CLOCK_MONOTONIC);
        if (getenv("CHECK")) {
            if (on_gpu) {
                static uint32_t pic[38400];
                if (!m0_vk_read(pc.vk, pic)) abort();
                for (int i=0;i<38400;i++) {
                    unsigned c = g->pixels[i/240][i%240];
                    unsigned rgb = 0xff000000u | ((c&31)<<19) | ((c&992)<<6) | ((c>>10&31)<<3);
                    if (pic[i]!=rgb) {
                        fprintf(stderr,"frame %lu (%d,%d) %x vs %x\n",frame,i%240,i/240,rgb,pic[i]);
                        abort();
                    }
                }
            }
        } else fprintf(stdout,"%lu %llu %.0f %.0f %.0f %.0f %u %.0f %.0f\n", frame,
            (unsigned long long)g->steps, prep-cpu,before-prep,ns(CLOCK_THREAD_CPUTIME_ID)-before,
            end-wait,bytes,gpu,end-start);
        pc.fast = 1;
        due += tick;''')
change('gba/runtime/gba_ppu.c','if (gba_video_capture_hook) gba_video_capture_hook(g, g->vcount);',
       '''if (gba_video_capture_hook) {
            gba_video_capture_hook(g, g->vcount);
            if (getenv("CHECK")) gba_draw_line(g);
        }''')
change('gba/runtime/gba_ppu.c','#include "gba_core.h"','#include <stdlib.h>\n#include "gba_core.h"')
change('consoles/pc/pc_vulkan.c','        config.extensions = extensions;', '''        if (getenv("WINDOW_CHECK")) config.image_usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        config.extensions = extensions;''')
change(play,'                if (!m0_vk_read(pc.vk, pic)) abort();','''                if (getenv("WINDOW_CHECK") && !pc.headless) {
                    static uint32_t window[720*480];
                    uint32_t w,h;
                    m0_vk_extent(pc.vk,&w,&h);
                    if (w!=720 || h!=480 || !m0_vk_read_window(pc.vk,window,w*h)) abort();
                    for (int i=0;i<38400;i++)
                        pic[i] = window[(i/240*3+1)*720+i%240*3+1] | 0xff000000u;
                } else if (!m0_vk_read(pc.vk, pic)) abort();''')
