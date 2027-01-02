/* SPDX-License-Identifier: MIT */
#include "widgets.h"
#include "modula_ui/noju_view.c"

_Static_assert(sizeof(noju_control_request)<=sizeof(mx_gesture),"gesture capacity");
_Static_assert(sizeof(noju_control_snapshot)<=sizeof(mx_readout),"snapshot capacity");

static bool create_surface(const mx_widgets *api,lv_obj_t *root,void (*panic)(void),void (*gate)(bool)) {
    if (!api || api->bytes!=sizeof(*api)) return false;
    widgets=api;
    panel_root=root;
    lv_obj_t *input,*channel;
    if (!modula_noju_view_create(root,&input,&channel,panic,gate)) return false;
    /* The host keeps its admitted input selectors across switches. */
    lv_obj_add_flag(input,LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(channel,LV_OBJ_FLAG_HIDDEN);
    return true;
}
static void sync_surface(const mx_readout *s) {
    modula_noju_view_sync((const noju_control_snapshot *)s->data);
}
static bool take_surface(mx_gesture *g) {
    return modula_noju_view_take_request((noju_control_request *)g->data);
}

/* Only the control owner accesses the session and musical state. */
static noju_control_snapshot status;
static unsigned saving_token;
static void read_surface(mx_readout *out,preset_session *cache,unsigned master) {
    session=cache;
    if (!status.generation) {
        status.generation=1;
        status.cursor=bank.selected;
        for (unsigned i=0;i<64;i++) modula_noju_entry(64+i,&status.users[i]);
    }
    status.revision++;
    status.preset=modula_noju_current_preset();
    status.edited=modula_noju_is_edited();
    status.recovered=modula_noju_recovered();
    status.filters=modula_noju_filters();
    status.saving=cache->target!=PRESET_NONE;
    status.master=master;
    strcpy(status.name,modula_noju_name());
    for (unsigned i=0;i<NOJU_CONTROL_COUNT;i++) {
        unsigned value=0;
        modula_noju_get_parameter(i+1,&value);
        status.values[i]=value;
    }
    memcpy(out->data,&status,sizeof(status));
    status.midi=status.invalid_request=status.filter_failed=false;
}
static void surface_program(unsigned slot,bool ok) {
    status.midi=true;
    status.cursor=slot;
    status.navigation=ok ? NAV_OK : NAV_EMPTY;
    status.generation++;
}
static void surface_saved(const preset_job *job) {
    status.save_result=job->result;
    status.save_completed=saving_token;
    if (job->result!=PRESET_OK) return;
    modula_noju_entry(job->slot,&status.users[job->slot-64]);
    if (session->switched) return;
    decode(job->data,&saved,NULL);
    memcpy(sound.name,saved.name,sizeof(sound.name));
    status.cursor=job->slot;
    status.navigation=NAV_OK;
    recovered=false;
}

static mx_action apply_surface(const mx_gesture *g,preset_session *cache,int *master) {
    /* Rejected stale generations leave the active sound intact. Recall is
     * explicit so it can establish a new generation of control values. */
    const noju_control_request *r=(const noju_control_request *)g->data;
    status.acknowledged=r->token;
    memset(status.results,0,sizeof(status.results));
    if (!r->token || (r->generation!=status.generation && r->operation!=NOJU_LOAD)) {
        status.invalid_request=true;
        return MX_REJECTED;
    }
    if ((r->edits & NOJU_MASTER_EDIT) && r->master>=0 && r->master<=100) *master=r->master;
    if (r->operation==NOJU_SAVE) {
        if (r->recall<64 || r->recall>=128 || r->name[NOJU_NAME] ||
            modula_noju_submit(r->recall,r->name,r->overwrite)!=PRESET_OK) return MX_REJECTED;
        saving_token=r->token;
        return MX_SUBMITTED;
    }
    if (r->operation==NOJU_RESET || r->operation==NOJU_LOAD) {
        bool reset=r->operation==NOJU_RESET;
        status.recall_result=reset ? modula_noju_reset() : modula_noju_program(r->recall);
        cache->remember=PRESET_NONE;
        status.navigation=NAV_OK;
        if (status.recall_result!=NOJU_RECALL_OK) {
            if (reset) return MX_REJECTED;
            status.navigation=status.recall_result==NOJU_RECALL_EMPTY ||
                (r->recall>=NOJU_FACTORY_COUNT && r->recall<64) ? NAV_EMPTY : NAV_ERROR;
            if (modula_noju_recall(NOJU_PRESET_INIT)!=NOJU_RECALL_OK) status.navigation=NAV_FAILED;
            cache->remember=PRESET_NONE;
        }
        status.cursor=reset ? bank.selected : r->recall;
        status.generation++;
        return MX_NAVIGATED;
    }
    for (unsigned i=0;i<2;i++)
        if ((r->filter_mask & (1u<<i)) && !modula_noju_filter(i,(r->filters>>i)&1))
            status.filter_failed=true;
    /* Waveform before duty, pan last, as in the reference owner. */
    static const uint8_t order[]={15,16,3,4,5,6,7,8,9,10,11,12,13,14,17,18,19,20,21,22,23,24,25,1,2};
    for (unsigned i=0;i<sizeof(order);i++) {
        unsigned k=order[i]-1;
        if (r->edits & (1u<<k))
            status.results[k]=modula_noju_set_parameter(k+1,r->values[k]);
    }
    return MX_CHANGED;
}
static const mx_panel surface_api={sizeof(mx_panel),create_surface,modula_noju_view_key,
    sync_surface,take_surface,read_surface,apply_surface,surface_saved,surface_program};
