/* Windows x64 libobs audio adapter. Audio is measured in place and never retained. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdbool.h>

/* Public libobs audio_data layout and obs_source_audio_capture_t calling convention. */
struct audio_data { uint8_t *data[8]; uint32_t frames; uint64_t timestamp; };
typedef void (*audio_cb)(void *, void *, const struct audio_data *, bool);
static void *(*get_source)(const char *);
static void (*release_source)(void *);
static void (*attach)(void *, audio_cb, void *);
static void (*detach)(void *, audio_cb, void *);
static bool (*is_muted)(const void *);
static bool (*is_removed)(const void *);
static uint32_t (*get_output_flags)(const void *);
enum { OBS_SOURCE_AUDIO = 1u << 1 };

struct input { void *source; volatile LONG peak; };
static struct input inputs[2];

static void measure(void *context, void *source, const struct audio_data *audio, bool muted)
{
    (void)source;
    if (!audio || !audio->frames || !audio->data[0]) return;
    struct input *input = context;
    float maximum = 0.0f;
    /* libobs delivers planar float audio to source audio capture callbacks. */
    for (unsigned ch = 0; !muted && ch < 8 && audio->data[ch]; ++ch) {
        const float *samples = (const float *)audio->data[ch];
        for (uint32_t i = 0; i < audio->frames; ++i) {
            float level = samples[i] < 0 ? -samples[i] : samples[i];
            if (level > maximum) maximum = level;
        }
    }
    LONG value = (LONG)((maximum > 1.0f ? 1.0f : maximum) * 100000.0f);
    LONG old = InterlockedCompareExchange(&input->peak, 0, 0);
    for (;;) {
        LONG observed = InterlockedCompareExchange(&input->peak, value > old ? value : old, old);
        if (observed == old) break;
        old = observed;
    }
}

__declspec(dllexport) int mw_init(void)
{
    HMODULE obs = GetModuleHandleW(L"obs.dll");
    if (!obs) return 0;
    get_source = (void *)GetProcAddress(obs, "obs_get_source_by_name");
    release_source = (void *)GetProcAddress(obs, "obs_source_release");
    attach = (void *)GetProcAddress(obs, "obs_source_add_audio_capture_callback");
    detach = (void *)GetProcAddress(obs, "obs_source_remove_audio_capture_callback");
    is_muted = (void *)GetProcAddress(obs, "obs_source_muted");
    is_removed = (void *)GetProcAddress(obs, "obs_source_removed");
    get_output_flags = (void *)GetProcAddress(obs, "obs_source_get_output_flags");
    return get_source && release_source && attach && detach && is_muted && is_removed && get_output_flags;
}

static void unbind(struct input *input)
{
    if (input->source) {
        detach(input->source, measure, input);
        release_source(input->source);
        input->source = NULL;
    }
    InterlockedExchange(&input->peak, -1);
}

__declspec(dllexport) void mw_reset(void)
{
    for (size_t i = 0; i < 2; ++i) unbind(&inputs[i]);
}

/* Results: -2 absent, -1 no fresh block, 0 fresh silence, >0 input peak. */
__declspec(dllexport) int mw_poll(unsigned slot, const char *name, int *muted, int *changed)
{
    if (slot >= 2 || !name || !muted || !changed) return -2;
    struct input *input = &inputs[slot];
    void *source = get_source(name);
    if (source && (is_removed(source) || !(get_output_flags(source) & OBS_SOURCE_AUDIO))) {
        release_source(source);
        source = NULL;
    }
    *changed = source != input->source;
    *muted = 0;
    if (*changed) {
        unbind(input);
        input->source = source;
        if (source) attach(source, measure, input);
    } else if (source) {
        release_source(source);
    }
    if (!input->source) return -2;
    *muted = is_muted(input->source);
    return InterlockedExchange(&input->peak, -1);
}
