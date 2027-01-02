/* SPDX-License-Identifier: MIT */
#include "catalog.h"
#include "services.h"
#include "amy.h"
#include "amy_midi.h"
#include "modula/record.h"
#include <stdatomic.h>
#include "modula/preset_worker.h"
#include "modula/noju_presets.h"
#include "../noyu/preset_record.h"
static void *borrowed;
static preset_session cache;
static preset_job job;
static bool worker;
static void run_job(void) { preset_execute(&job); }
bool mx_storage_ready(void) { return worker && borrowed && cache.bank==borrowed; }


static mx_view view, published;
static mx_switch sw;
static mx_mapping mapping, defaults, baseline, transaction;
static modula_sound_v1 baseline_sound;
static bool baseline_valid;
static midi_settings route_sample;
/* Voluntary maintenance may use a different controller than Save MIDI.
 * Keep that controller for one return to the same instrument only. */
static midi_settings learn_route;
static uint32_t learn_identity;
static bool same_route(const midi_settings *a,const midi_settings *b) {
    return a->channel==b->channel && a->r11_source==b->r11_source &&
        !memcmp(a->id,b->id,sizeof(a->id));
}
static modula_sound_v1 sound;
static modula_detail_v1 detail;
static modula_entry_v1 entry;
static _Alignas(16) unsigned char state[MODULA_STATE_MAX];
static const mx_device *device;
static const preset_store *disk;
static atomic_uint guard;
static struct {
    unsigned cmd, a, b, epoch;
    uint32_t preset_selection;
    mx_gesture gesture;
    char name[PRESET_NAME_MAX+1];
} request;
static mx_gesture gesture;
static const mx_panel *panel;
static uint8_t pc[2], held[16][128];
static bool queued, playing;
static unsigned origin, source_key;
static bool pending_update, preset_edits_pending;

static int32_t voice(void *ctx, uint32_t shape, uint32_t gain) {
    (void)ctx;
    static const amy_voice_layout layout = {
        .channel=1, .voices=6, .stride=2, .offsets={0,1}, .smooth_ms=30,
        .filter_smooth_ms=20, .lowpass=AMY_WIRE_LPF
    };
    if (shape || gain > 1000) return -1;
    amy_voice_patch patch = {0};
    snprintf(patch.wire, sizeof(patch.wire),
             "v0w0f440,1,0,0,0,0,1a0.%04u,0,1,1A8,1,90,0.7,130,0Zv1a0,0,0,0Z", (unsigned)gain * 4);
    return amy_voice_open(&layout, &patch) ? 0 : -1;
}
static int32_t level(void *ctx, uint32_t value) {
    (void)ctx;
    amy_voice_edit edit = {.field=AMY_GAIN, .value=value / 2500.f};
    return value <= 1000 && amy_voice_apply(&edit) == AMY_EDIT_OK ? 0 : -1;
}
static int32_t close_voice(void *ctx) {
    (void)ctx;
    return amy_voice_close() ? 0 : -1;
}
static void send_note(unsigned key, unsigned velocity) {
    uint8_t msg[] = {velocity ? 0x90 : 0x80, key, velocity};
    amy_event_midi_message_received(msg, 3, 0);
}
static int32_t note(void *ctx, uint32_t key, uint32_t velocity) {
    (void)ctx;
    if (key > 127 || velocity > 127) return -1;
    if (velocity) held[origin][source_key] = key + 1;
    send_note(key, velocity);
    return 0;
}
static modula_host_v1 host = {MODULA_ABI_V1, sizeof(host), NULL,
    voice, level, note, close_voice, &modula_services, NULL, &sound, &detail, &panel, &borrowed};

static int call(unsigned op, unsigned a, unsigned b) {
    return entry ? entry(&host, state, op, a, b) : -1;
}

/* These two existing schemas store a name in the record. Other ABI v1
 * banks stay opaque and get the same picker and numbered destinations. */
static int preset_name_offset(const preset_bank *bank) {
    if (bank->identity==NOJU_BANK_ID && bank->schema==3 && bank->size==NOJU_V3_SIZE)
        return NOJU_V1_SIZE;
    if (bank->identity==NOYU_BANK_ID && bank->schema==NOYU_PRESET_SCHEMA && bank->size==NOYU_PRESET_SIZE)
        return NOYU_NAME_OFFSET;
    return -1;
}
static void describe_preset(unsigned slot) {
    uint8_t bytes[PRESET_MAX];
    mx_preset_slot *item=&view.presets[slot];
    *item=(mx_preset_slot){.status=preset_cached_get(&cache,slot,bytes,cache.bank->size)};
    int offset=preset_name_offset(cache.bank);
    if (item->status==PRESET_OK && offset>=0)
        memcpy(item->name,bytes+offset,PRESET_NAME_MAX);
}
static void describe_preset_edits(void) {
    uint8_t original[PRESET_MAX];
    view.preset_edited=sound.size==cache.bank->size &&
        (preset_cached_get(&cache,sound.program,original,sound.size)!=PRESET_OK ||
         memcmp(sound.bytes,original,sound.size)!=0);
}
static bool publish(void) {
    view.panel=mx_playing()?panel:NULL;
    if (mx_playing() && preset_edits_pending) {
        // MIDI edits can arrive under the transport lock. Inspect the sound
        // once here after the owner has drained MIDI and released that lock.
        if (!call(MODULA_MODULE_CAPTURE,0,0)) describe_preset_edits();
        preset_edits_pending=false;
    }
    if (view.panel) panel->read(&view.readout,&cache,view.master);
    if (atomic_exchange(&guard,1)) return false;
    view.bank = sw.bank;
    view.mode = sw.mode;
    view.epoch = sw.epoch;
    view.revision++;
    published = view;
    mx_screen_published();
    atomic_store(&guard,0);
    return true;
}
bool mx_snapshot(mx_view *dst) {
    if (atomic_exchange(&guard,1)) return false;
    bool changed = dst->revision != published.revision;
    if (changed) *dst = published;
    atomic_store(&guard,0);
    return changed;
}
bool mx_request(uint32_t epoch, unsigned cmd, unsigned a, unsigned b) {
    if (atomic_exchange(&guard,1)) return false;
    bool ok = !request.cmd && published.epoch == epoch;
    if (ok) request = (__typeof__(request)){.cmd=cmd,.a=a,.b=b,.epoch=epoch};
    atomic_store(&guard,0);
    return ok;
}
bool mx_submit_gesture(uint32_t epoch,const mx_gesture *g) {
    if (atomic_exchange(&guard,1)) return false;
    bool ok=!request.cmd && published.epoch==epoch;
    if (ok) {
        request=(__typeof__(request)){.cmd=MX_PANEL,.epoch=epoch,.gesture=*g};
    }
    atomic_store(&guard,0);
    return ok;
}
bool mx_request_save_as(uint32_t epoch,uint32_t selection,unsigned slot,const char *name,bool overwrite) {
    if (!name || (*name && !preset_name_valid(name)) || atomic_exchange(&guard,1)) return false;
    bool ok=!request.cmd && published.epoch==epoch;
    if (ok) {
        request=(__typeof__(request)){.cmd=MX_PRESET_SAVE_AS,.a=slot,.b=overwrite,
                                     .epoch=epoch,.preset_selection=selection};
        strcpy(request.name,name);
    }
    atomic_store(&guard,0);
    return ok;
}
unsigned mx_current_bank(void) { return sw.bank; }
bool mx_playing(void) { return playing && sw.mode == MX_PLAY; }
void mx_clear_input(void) {
    memset(held, 0, sizeof(held));
    memset(sw.pending, 0, sizeof(sw.pending));
    queued = false;
    if (playing) pending_update=true;
}

static bool available(void *ctx, unsigned bank) {
    (void)ctx;
    return bank && bank <= 32 && view.items[bank-1].identity &&
           mx_check(bank, &view.items[bank-1]);
}
static void describe_route(void);
static bool quiesce(void *ctx) {
    (void)ctx;
    device->route(&mapping.route,false);
    describe_route();
    playing = false;
    device->fence();
    if (device->detach && !device->detach()) return false;
    mx_clear_input();
    if (worker) {
        if (cache.active || !preset_worker_stop(1000)) return false;
        worker=false;
    }
    borrowed=NULL;
    if (call(MODULA_MODULE_STOP,0,0)) return false;
    return device->stop();
}
static bool release(void *ctx) {
    (void)ctx;
    if (!mx_close()) return false;
    entry = NULL;
    panel = NULL;
    return true;
}
/* Both dialogs use the same bounded draft. In PLAY the reference is
 * the live mapping. In maintenance only the validated session counts. */
static void draft_list(const mx_mapping *reference) {
    view.changes=0;
    for (unsigned i=0;i<view.count;i++) {
        view.params[i].cc=-1;
        view.params[i].draft_cc=-1;
    }
    for (unsigned c=1;c<120;c++) {
        unsigned id=reference->controls[c];
        if (id && id<=view.count) view.params[id-1].cc=c;
        id=transaction.controls[c];
        if (id && id<=view.count) view.params[id-1].draft_cc=c;
    }
    for (unsigned i=0;i<view.count;i++)
        view.changes+=view.params[i].cc!=view.params[i].draft_cc;
}
static void reset_draft(const mx_mapping *reference) {
    transaction=*reference;
    view.learn_result=view.conflict=0;
    draft_list(reference);
}
static bool refresh(void) {
    if (call(MODULA_MODULE_CAPTURE,0,0) || sound.program>=PRESET_COUNT ||
        sound.identity!=detail.identity || sound.schema!=detail.schema ||
        !sound.size || sound.size>sizeof(sound.bytes)) return false;
    view.slot = sound.program;
    describe_preset_edits();
    preset_edits_pending=false;
    for (unsigned i=0; i<view.count; ++i) {
        int v = call(MODULA_MODULE_READ,i+1,0);
        if (v < view.params[i].low || v > view.params[i].high) return false;
        view.params[i].value = v;
    }
    draft_list(&mapping);
    return true;
}
static const char *route_name(const midi_settings *route) {
    const char *name=route->label;
    if (!*name) {
#ifdef _WIN32
        name="Unassigned";
#else
        name=route->r11_source==MIDI_R11_USB ? "USB" :
            route->r11_source==MIDI_R11_UNASSIGNED ? "Unassigned" : "TRS";
#endif
    }
    return name;
}
static void describe_route(void) {
    view.channel=mapping.route.channel;
    snprintf(view.device,sizeof(view.device),"%s",route_name(&mapping.route));
}
static void remember_session(void) {
    baseline=mapping;
    baseline_sound=sound;
    baseline_valid=true;
    describe_route();
    view.saved=true;
    view.saved_slot=sound.program;
    view.saved_channel=mapping.route.channel;
    snprintf(view.saved_device,sizeof(view.saved_device),"%s",view.device);
    for (unsigned i=0;i<view.count;i++) {
        view.params[i].saved=view.params[i].value;
        view.params[i].saved_cc=view.params[i].cc;
    }
}
static bool recall_preset(unsigned program,bool fallback) {
    bool ok=preset_cached_recall(&cache,program)==PRESET_OK;
    if (!ok && (!fallback || !panel || preset_cached_recall(&cache,0)!=PRESET_OK)) return false;
    if (panel && mx_playing()) panel->program(program,ok);
    view.preset_cursor=program;
    view.preset_selection++;
    /* Only explicit Save MIDI selects a program at next activation. */
    cache.remember=PRESET_NONE;
    view.dirty = true;
    return refresh();
}
static bool recall(void *ctx, unsigned program) {
    (void)ctx;
    return recall_preset(program,true);
}
static bool eligible(unsigned c);
static mx_start start(void *ctx, unsigned bank, unsigned program) {
    (void)ctx;
    mx_item *item = &view.items[bank-1];
    entry = mx_open(bank,item);
    if (!entry) return MX_REFUSED;
    int size = entry(&host,NULL,MODULA_MODULE_PROBE,0,0);
    if (size <= 0 || size > MODULA_STATE_MAX) goto refuse;
    memset(state,0,sizeof(state));
    if (!device->start()) {
        if (!device->stop()) return MX_UNSAFE;
        goto refuse;
    }
    if (call(MODULA_MODULE_START,0,0)) {
        if (!device->stop()) return MX_UNSAFE;
        goto refuse;
    }
    view.master=100;
    panel=NULL;
    if (call(MODULA_MODULE_DESCRIBE,0,0) || detail.identity != item->identity ||
        detail.schema!=item->schema || !detail.count || detail.count > 32) goto stop;
    if (panel && (panel->bytes!=sizeof(mx_panel) || !panel->create || !panel->key ||
        !panel->read || !panel->take || !panel->sync || !panel->apply || !panel->saved ||
        !panel->program)) goto stop;
    if (!borrowed || ((preset_bank *)borrowed)->identity != item->identity ||
        ((preset_bank *)borrowed)->schema != item->schema ||
        ((preset_bank *)borrowed)->store != disk) goto stop;
    preset_session_open(&cache,borrowed);
    worker=preset_worker_start(device->wake);
    if (!worker) goto stop;
    view.count = detail.count;
    mapping = (mx_mapping){.route.channel = 1};
    for (unsigned i=0; i<view.count; i++) {
        detail.default_cc=0;
        if (call(MODULA_MODULE_DETAIL,i+1,0) || detail.low > detail.high ||
            detail.high > 65535 || !memchr(detail.label,0,sizeof(detail.label))) goto stop;
        if (eligible(detail.default_cc)) mapping.controls[detail.default_cc]=i+1;
        memcpy(view.params[i].label,detail.label,sizeof(detail.label));
        view.params[i].low = detail.low;
        view.params[i].high = detail.high;
    }
    if (midi_settings_load(disk,&mapping.route)!=PRESET_OK ||
#ifdef _WIN32
        mapping.route.r11_source
#else
        mapping.route.id[0]
#endif
    ) mapping.route=(midi_settings){.channel=1};
    defaults=mapping;
    view.learnable=false;
    view.learn_result=0;
    view.recording=view.candidate=view.conflict=view.heard_channel=0;
    baseline_valid=false;
    view.saved=false;
    if (mx_load_session(disk,&mapping,&sound,item->identity) &&
#ifdef _WIN32
        !mapping.route.r11_source
#else
        !mapping.route.id[0]
#endif
    ) {
        for (unsigned c=0; c<128; c++)
            if (mapping.controls[c] > view.count || !eligible(c)) mapping.controls[c] = 0;
        if (sound.schema==item->schema && !call(MODULA_MODULE_RESTORE,0,0)) {
            if (!refresh()) goto stop;
            remember_session();
        }
    }
    if (!view.saved) {
        mapping=defaults;
        baseline=defaults;
        preset_bank *b=borrowed;
        baseline_sound=(modula_sound_v1){.identity=b->identity,.schema=b->schema,.size=b->size};
        baseline_valid=b->size<=sizeof(baseline_sound.bytes) && b->factory(0,baseline_sound.bytes)
            && b->valid(baseline_sound.bytes);
        if (program==MX_LOCAL && b->selected!=0 && !recall(NULL,0)) goto stop;
    }
    bool audition=learn_identity && learn_identity==item->identity &&
        sw.bank==bank && program==MX_LOCAL && !same_route(&mapping.route,&learn_route);
    if (audition) mapping.route=learn_route;
    describe_route();
    if (program != MX_LOCAL && !recall(NULL,program)) goto stop;
    if (!refresh() || sound.identity != item->identity || sound.schema!=item->schema) goto stop;
    if (program==MX_LOCAL) view.preset_cursor=view.slot;
    view.preset_named=preset_name_offset(cache.bank)>=0;
    for (unsigned i=0;i<PRESET_COUNT;i++) describe_preset(i);
    view.preset_revision++;
    reset_draft(&mapping);
    view.dirty = audition || program != MX_LOCAL;
    uint8_t last[9] = {'M','X','L','1',bank};
    record_put32(last+5,item->identity);
    uint8_t old[10];
    size_t n;
    if (disk->read("mx-last",old,sizeof(old),&n) != PRESET_OK || n != 9 || memcmp(old,last,9))
        if (!disk->replace("mx-last",last,9)) view.result = -1;
    device->route(&mapping.route,true);
    mx_route(&sw,1,mapping.route.channel);
    device->fence();
    mx_clear_input();
    playing = true;
    return MX_STARTED;
stop:
    if (!quiesce(NULL)) return MX_UNSAFE;
refuse:
    return release(NULL) ? MX_REFUSED : MX_UNSAFE;
}

bool mx_boot(const preset_store *store, const mx_device *platform) {
    static const mx_ops ops = {available,quiesce,release,start,recall};
    disk = store;
    host.storage = disk;
    device = platform;
    learn_identity=0;
    mx_scan(disk,view.items);
    sw = (mx_switch){.mode=MX_MAINTENANCE,.ops=&ops,.epoch=1};
    uint8_t last[10];
    size_t n;
    if (disk->read("mx-last",last,sizeof(last),&n)==PRESET_OK && n==9 &&
        !memcmp(last,"MXL1",4) && last[4] && last[4]<=32) {
        uint8_t id[4];
        record_put32(id,view.items[last[4]-1].identity);
        if (!memcmp(id,last+5,4)) sw.bank=last[4];
    }
    mx_exit(&sw);
    pending_update = !publish();
    return sw.mode != MX_RETAINED;
}

static bool eligible(unsigned c) {
    return c>0 && c<120 && c!=32 && c!=64 && c!=6 && c!=38 && (c<96 || c>101);
}
bool mx_learning(void) {
    return sw.mode==MX_MAINTENANCE && view.learnable && view.recording!=0;
}
void mx_learn_input(const uint8_t *b,size_t n,bool admitted) {
    if (!mx_learning() || !admitted || !b || n!=3 || (b[0]&240)!=0xb0 ||
        !eligible(b[1]) || b[2]>127) return;
    unsigned ch=(b[0]&15)+1;
    if (view.channel && ch!=view.channel) return;
    view.candidate=b[1];
    view.heard_channel=ch;
    pending_update=true;
}
static bool disarm(void) {
    bool active=view.recording!=0;
    view.recording=view.candidate=view.heard_channel=0;
    if (!active || device->capture(false)) return true;
    sw.mode=MX_RETAINED;
    return false;
}
void mx_learn_lost(void) {
    if (!mx_learning()) return;
    disarm();
    view.result=-1;
    pending_update=true;
}
static bool assign(mx_mapping *m,unsigned id,unsigned cc) {
    view.conflict=0;
    if (!id || id>view.count || (cc && !eligible(cc))) return false;
    if (cc && m->controls[cc] && m->controls[cc]!=id) {
        view.conflict=m->controls[cc];
        return false;
    }
    for (unsigned c=1;c<128;c++) if (m->controls[c]==id) m->controls[c]=0;
    if (cc) m->controls[cc]=id;
    return true;
}
static bool can_learn(void) {
    return view.learnable && baseline_valid && sw.bank &&
        view.items[sw.bank-1].identity==baseline_sound.identity;
}
static bool save_learn(void) {
    if (!can_learn() || view.recording) return false;
    view.conflict=0;
    view.learn_result=1;
    if (!view.changes) return true;
    /* The draft inherited its route and sound reference from baseline.
     * Failed replacement leaves the previous record and the draft intact. */
    if (!mx_save_session(disk,&transaction,&baseline_sound)) {
        view.learn_result=3;
        return false;
    }
    baseline=transaction;
    reset_draft(&baseline);
    view.learn_result=2;
    return true;
}
static bool learn(unsigned id,bool clear) {
    if (!can_learn() || !id || id>view.count || !device->capture) return false;
    view.conflict=0;
    view.learn_result=0;
    if (view.recording && (clear || id!=view.recording)) return false;
    if (!clear && !view.recording) {
        view.candidate=view.heard_channel=0;
        if (!device->capture(true)) return false;
        view.recording=id;
        return true;
    }
    unsigned cc=view.candidate;
    if (!disarm()) return false;
    if (!clear && !cc) { view.learn_result=1; return true; }
    if (!assign(&transaction,id,cc)) return false;
    draft_list(&baseline);
    return true;
}
bool mx_shutdown(void) {
    if (!disarm()) return false;
    mx_stage(NULL);
    if (cache.active) {
        if (!preset_worker_take(2000)) return false;
        preset_complete(&cache,&job);
        if (panel) panel->saved(&job);
        sw.writing=false;
    }
    if (sw.mode == MX_MAINTENANCE) return true;
    return mx_gear_release(&sw,2000,false) && mx_confirm(&sw,true);
}

static bool edit(unsigned id, unsigned value) {
    if (!id || id>view.count || value>(unsigned)view.params[id-1].high ||
        value<(unsigned)view.params[id-1].low || call(MODULA_MODULE_PARAMETER,id,value))
        return false;
    view.params[id-1].value = value;
    view.dirty = true;
    preset_edits_pending=true;
    return true;
}

/* Called only from the serialized MIDI drain. Defer PC until outside
 * transport locks and discard the remainder of the old generation. */
bool mx_input(const uint8_t *msg, size_t n, unsigned channel) {
    if (!mx_playing() || queued || !msg || n<2 || n>3 || msg[1]>127 ||
        (n==3 && msg[2]>127)) return true;
    origin = msg[0]&15;
    source_key = msg[1];
    if (channel && origin+1 != channel) return true;
    if (channel != sw.channel) {
        mx_route(&sw,1,channel);
        view.dirty=true;
        pending_update=true;
    }
    switch (msg[0]&240) {
    case 0xc0:
        if (n==2) { memcpy(pc,msg,2); queued=true; }
        return true;
    case 0xb0:
        if (n!=3) return true;
        if (!msg[1] || msg[1]==32) return mx_midi(&sw,sw.epoch,1,msg,n);
        if (mapping.controls[msg[1]]) {
            unsigned id = mapping.controls[msg[1]];
            unsigned lo=view.params[id-1].low, hi=view.params[id-1].high;
            view.result=edit(id,lo+((hi-lo)*msg[2]+63)/127) ? 1 : -1;
            pending_update=true;
            return true;
        }
        if (msg[1]==123) mx_clear_input();
        break;
    case 0x80: case 0x90: {
        if (n!=3) return true;
        unsigned prior=held[origin][source_key];
        if (prior) {
            held[origin][source_key]=0;
            bool other=false;
            for (unsigned i=0; i<16; i++) other |= held[i][source_key]==prior;
            if (!other) send_note(prior-1,0);
        }
        if ((msg[0]&240)==0x90 && msg[2]) call(MODULA_MODULE_NOTE,msg[1],msg[2]);
        return true;
    }
    }
    return false;
}

static void set_master(unsigned volume) {
    amy_event ev=amy_default_event();
    ev.bus=0;
    ev.volume=volume/100.f;
    amy_add_event(&ev);
    view.master=volume;
}
static bool dispatch_save(void) {
    if (!preset_dispatch(&cache,&job)) return false;
    if (!preset_worker_send(run_job)) {
        job.result=PRESET_IO;
        preset_complete(&cache,&job);
        if (panel) panel->saved(&job);
        return false;
    }
    sw.writing=true;
    return true;
}
static bool save_preset(unsigned slot,const char *name,bool overwrite) {
    if (slot<PRESET_USER || slot>=PRESET_COUNT || call(MODULA_MODULE_CAPTURE,0,0) ||
        sound.size!=cache.bank->size || sound.identity!=cache.bank->identity ||
        sound.schema!=cache.bank->schema) return false;
    if (name) {
        int offset=preset_name_offset(cache.bank);
        if (offset>=0) {
            if (!preset_name_valid(name)) return false;
            memset(sound.bytes+offset,0,PRESET_NAME_MAX);
            memcpy(sound.bytes+offset,name,strlen(name));
        } else if (*name) return false;
    }
    return preset_submit(&cache,slot,sound.bytes,sound.size,overwrite)==PRESET_OK && dispatch_save();
}
static bool execute(unsigned cmd,unsigned a,unsigned b,const char *name,uint32_t selection) {
    if (sw.mode==MX_MAINTENANCE) {
        if (cmd==MX_LEARN_SAVE) return save_learn();
        if (cmd==MX_RECORD || cmd==MX_FORGET) return learn(a,cmd==MX_FORGET);
        if (cmd==MX_DISARM || cmd==MX_LEAVE) {
            if (!disarm()) return false;
            if (view.learnable) reset_draft(&baseline);
            if (cmd==MX_DISARM) return true;
        }
        if (view.recording) return false;
        if (cmd==MX_STAGE) return mx_stage(&view.staged);
        if (cmd==MX_CANCEL || cmd==MX_LEAVE) {
            mx_stage(NULL);
            view.staged=(mx_item){0};
            if (cmd==MX_CANCEL) return true;
            bool resumed=mx_exit(&sw);
            learn_identity=0;
            return resumed;
        }
        if (!a || a>32) return false;
        if (cmd==MX_EXPORT || cmd==MX_IMPORT) {
            if (entry || !view.items[a-1].identity) return false;
            entry=mx_open(a,&view.items[a-1]);
            if (!entry) return false;
            borrowed=NULL;
            bool ok=entry(&host,NULL,MODULA_MODULE_PROBE,0,0)>0 &&
                !entry(&host,NULL,MODULA_MODULE_BANK,0,0) && borrowed &&
                ((preset_bank *)borrowed)->identity==view.items[a-1].identity &&
                mx_exchange(borrowed,cmd==MX_IMPORT,b);
            borrowed=NULL;
            if (!release(NULL)) { sw.mode=MX_RETAINED; return false; }
            return ok;
        }
        if (cmd!=MX_INSTALL && cmd!=MX_REMOVE) return false;
        if (cmd==MX_INSTALL) {
            if (!view.staged.identity) return false;
            for (unsigned i=0;i<32;i++)
                if (i!=a-1 && view.items[i].identity==view.staged.identity) return false;
            /* Only after the user has approved this exact digest. */
            entry=mx_preview();
            if (!entry) return false;
            borrowed=NULL;
            int bytes=entry(&host,NULL,MODULA_MODULE_PROBE,0,0);
            bool compatible=bytes>0 && bytes<=MODULA_STATE_MAX &&
                !entry(&host,NULL,MODULA_MODULE_BANK,0,0) && borrowed;
            const preset_bank *bank=borrowed;
            compatible=compatible && bank->identity==view.staged.identity && bank->schema==view.staged.schema &&
                bank->size && bank->size<=PRESET_MAX && bank->valid && bank->factory &&
                bank->apply && bank->store==disk;
            borrowed=NULL;
            if (!release(NULL)) { sw.mode=MX_RETAINED; return false; }
            if (!compatible) return false;
        }
        if (!mx_commit(a,cmd==MX_INSTALL ? &view.staged : NULL)) return false;
        mx_stage(NULL);
        view.staged=(mx_item){0};
        if (a==sw.bank) {
            view.learnable=false;
            learn_identity=0;
        }
        mx_scan(disk,view.items);
        return cmd==MX_REMOVE ? !view.items[a-1].identity : !!view.items[a-1].identity;
    }
    if (!mx_playing()) return false;
    switch (cmd) {
    case MX_PANEL: {
        if (!panel) return false;
        int volume=-1;
        mx_action result=panel->apply(&gesture,&cache,&volume);
        if (volume>=0 && volume<=100) set_master(volume);
        if (result==MX_SUBMITTED) {
            if (!dispatch_save()) return false;
        } else if (result!=MX_REJECTED) view.dirty=true;
        return result!=MX_REJECTED && refresh();
    }
    case MX_MASTER:
        if (a>100) return false;
        set_master(a);
        return true;
    case MX_PICK: return mx_select(&sw,a,MX_LOCAL);
    case MX_MAINTAIN:
        if (!mx_gear_release(&sw,a,false) || !mx_confirm(&sw,true)) return false;
        view.learnable=baseline_valid;
        reset_draft(&baseline);
        learn_identity=view.learnable ? baseline_sound.identity : 0;
        learn_route=mapping.route;
        return true;
    case MX_PARAMETER: return edit(a,b);
    case MX_RESET: return recall_preset(view.slot,false);
    case MX_PROGRAM: return a<128 && recall(NULL,a);
    case MX_SAVE: return save_preset(a,NULL,true);
    case MX_PRESET_SAVE_AS:
        // A Program Change can run before the queued Save reaches this owner.
        return selection==view.preset_selection && save_preset(a,name,b!=0);
    case MX_DISARM:
        reset_draft(&mapping);
        return true;
    case MX_ASSIGN:
        if (!assign(&transaction,a,b)) return false;
        draft_list(&mapping);
        return true;
    case MX_MIDI_SAVE:
        view.conflict=0;
        device->route(&transaction.route,false);
        if (call(MODULA_MODULE_CAPTURE,0,0) || !mx_save_session(disk,&transaction,&sound)) return false;
        mapping=transaction;
        draft_list(&mapping);
        remember_session();
        view.dirty=false;
        return true;
    default: return false;
    }
}

void mx_tick(void) {
    if (sw.writing) {
        if (!preset_worker_take(0)) return;
        if (preset_complete(&cache,&job)) {
            view.preset_cursor=job.slot;
            view.preset_selection++;
        }
        if (panel) panel->saved(&job);
        if (job.result==PRESET_OK) {
            describe_preset(job.slot);
            view.preset_revision++;
        }
        sw.writing=false;
        view.result = job.result==PRESET_OK && refresh() ? 1 : -1;
        pending_update=true;
    }
    /* Route changes can be acknowledged without an incoming MIDI event. */
    static unsigned ticks;
    if (mx_playing() && (++ticks % 32)==0) {
        route_sample=(midi_settings){0};
        device->route(&route_sample,false);
        if (!same_route(&route_sample,&mapping.route)) {
            mapping.route=route_sample;
            describe_route();
            view.dirty=true;
            pending_update=true;
        }
    }
    if (queued) {
        queued=false;
        view.result=mx_midi(&sw,sw.epoch,1,pc,2) ? 1 : -1;
        pending_update=true;
    }
    if (!atomic_exchange(&guard,1)) {
        __typeof__(request) r=request;
        request.cmd=0;
        atomic_store(&guard,0);
        if (r.cmd && r.epoch==sw.epoch) {
            view.result=0;
            if (r.cmd==MX_PANEL) gesture=r.gesture;
            bool accepted=execute(r.cmd,r.a,r.b,r.name,r.preset_selection);
            view.accepted=accepted && view.result>=0;
            view.completed++;
            view.result=view.accepted ? 1 : -1;
            pending_update=true;
        }
    }
    if (pending_update && !sw.writing) pending_update=!publish();
}
