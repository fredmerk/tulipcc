/* SPDX-License-Identifier: MIT */
#include "widgets.h"
#include "modula_ui/noju_view.c"

_Static_assert(sizeof(noju_control_request)<=sizeof(mx_gesture),"gesture capacity");
_Static_assert(sizeof(noju_control_snapshot)<=sizeof(mx_readout),"snapshot capacity");

static bool create_surface(const mx_widgets *api,lv_obj_t *root,void (*panic)(void),void (*gate)(bool)) {
    if (!api || api->bytes!=sizeof(*api)) return false;
    widgets=api;
    panel_root=root;
    return modula_noju_view_create(root,NULL,NULL,panic,gate);
}
static bool key_surface(const char *text,int key) {
    (void)text;
    (void)key;
    return false;
}
static void sync_surface(const mx_readout *s) {
    modula_noju_view_sync((const noju_control_snapshot *)s->data);
}
static bool take_surface(mx_gesture *g) {
    return modula_noju_view_take_request((noju_control_request *)g->data);
}

/* Only the control owner accesses the session and musical state. */
static noju_control_snapshot status;
static void read_surface(mx_readout *out,preset_session *cache,unsigned master) {
    session=cache;
    if (!status.generation) {
        status.generation=1;
        status.cursor=bank.selected;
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
    if (!++status.save_completed) ++status.save_completed;
    status.save_result=job->result;
    if (job->result!=PRESET_OK) return;
    if (session->switched) return;
    decode(job->data,&saved,NULL);
    memcpy(sound.name,saved.name,sizeof(sound.name));
    status.cursor=job->slot;
    status.navigation=NAV_OK;
    recovered=false;
}

static mx_action apply_surface(const mx_gesture *g,preset_session *cache,int *master) {
    (void)cache;
    (void)master;
    /* Rejected stale generations leave the active sound intact. Recall is
     * explicit so it can establish a new generation of control values. */
    const noju_control_request *r=(const noju_control_request *)g->data;
    status.acknowledged=r->token;
    memset(status.results,0,sizeof(status.results));
    if (!r->token || r->generation!=status.generation || r->operation) {
        status.invalid_request=true;
        return MX_REJECTED;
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
static const mx_panel surface_api={sizeof(mx_panel),create_surface,key_surface,
    sync_surface,take_surface,read_surface,apply_surface,surface_saved,surface_program};
