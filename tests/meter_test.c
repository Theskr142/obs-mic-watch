/* Standalone Windows test of the callback and reference lifecycle, using mock libobs sources. */
#undef NDEBUG
#include "../src/meter.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct mock_source {
    int refs;
    bool muted, removed;
    uint32_t flags;
    audio_cb callback;
    void *context;
};

static struct mock_source mic = {.flags = OBS_SOURCE_AUDIO}, guest = {.flags = OBS_SOURCE_AUDIO};
static struct mock_source logo = {.flags = 1};
static struct mock_source *selected;
static void *lookup(const char *name)
{
    struct mock_source *source = strcmp(name, "Guest") == 0 ? &guest : selected;
    if (source) ++source->refs;
    return source;
}
static void release(void *ptr)
{
    struct mock_source *source = ptr;
    assert(source->refs > 0);
    --source->refs;
}
static void subscribe(void *ptr, audio_cb cb, void *context)
{
    struct mock_source *source = ptr;
    assert(source->refs == 1 && !source->callback && (source->flags & OBS_SOURCE_AUDIO));
    source->callback = cb;
    source->context = context;
}
static void unsubscribe(void *ptr, audio_cb cb, void *context)
{
    struct mock_source *source = ptr;
    assert(source->refs == 1 && source->callback == cb && source->context == context);
    source->callback = NULL;
    source->context = NULL;
}
static bool muted(const void *p) { return ((const struct mock_source *)p)->muted; }
static bool removed(const void *p) { return ((const struct mock_source *)p)->removed; }
static uint32_t flags(const void *p) { return ((const struct mock_source *)p)->flags; }

int main(void)
{
    get_source = lookup;
    release_source = release;
    attach = subscribe;
    detach = unsubscribe;
    is_muted = muted;
    is_removed = removed;
    get_output_flags = flags;
    int mute, changed;
    mw_reset();
    assert(mw_poll(0, "Mic", &mute, &changed) == -2 && !changed && !mute);
    selected = &mic;
    assert(mw_poll(0, "Mic", &mute, &changed) == -1 && changed && !mute && mic.refs == 1);
    assert(mw_poll(1, "Guest", &mute, &changed) == -1 && changed && guest.refs == 1);

    float left[] = {0.125f, -0.25f}, right[] = {0, -0.75f};
    struct audio_data audio = {.data = {(uint8_t *)left, (uint8_t *)right}, .frames = 2};
    mic.callback(mic.context, &mic, &audio, false);
    right[1] = 0;
    mic.callback(mic.context, &mic, &audio, false);
    assert(mw_poll(0, "Mic", &mute, &changed) == 75000 && !changed && !mute);
    assert(mw_poll(0, "Mic", &mute, &changed) == -1 && !changed && mic.refs == 1);
    mic.muted = true;
    mic.callback(mic.context, &mic, &audio, true);
    assert(mw_poll(0, "Mic", &mute, &changed) == 0 && mute);
    assert(mw_poll(1, "Guest", &mute, &changed) == -1 && !changed && !mute);

    mic.callback(mic.context, &mic, &audio, false);
    selected = &logo; /* Same name now identifies a video-only source. */
    assert(mw_poll(0, "Mic", &mute, &changed) == -2 && changed && !mute);
    assert(!mic.refs && !mic.callback && !logo.refs && !logo.callback);
    assert(mw_poll(0, "Mic", &mute, &changed) == -2 && !changed);
    selected = &mic;
    mic.removed = true;
    assert(mw_poll(0, "Mic", &mute, &changed) == -2 && !changed && !mic.refs);
    mic.removed = false;
    assert(mw_poll(0, "Mic", &mute, &changed) == -1 && changed && mute);
    mw_reset();
    mw_reset();
    assert(!mic.refs && !mic.callback && !guest.refs && !guest.callback);
    puts("Meter binding, sample peaks, mute, source replacement, and cleanup passed");
    return 0;
}
