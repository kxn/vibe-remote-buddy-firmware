/* Exercise the production state machine with scripted ATT replies. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include "../firmware/adapters/rc003/rc003_adapter.c"

static unsigned failures, writes, reads, searches;
static int write_result;
static uint16_t searched_uuid;
static bool voice_wanted;
static unsigned voice_events[6];
static int read_value(void *u,uint16_t h) {(void)u;(void)h;reads++;return 0;}
static int write_command(void *u,uint16_t h,const uint8_t *v,uint16_t n) {
    (void)u;if(h==43)assert(n==1 && v[0]==1);writes++;return write_result;
}
static int search(void *u,uint16_t start,uint16_t end,uint16_t uuid) {
    (void)u;(void)start;(void)end;searches++;searched_uuid=uuid;return 0;
}
static const rbp_gatt_client_t gatt={
    .read_value=read_value,.write_command=write_command,.read_chars_by_uuid16=search};

void rbp_server_set_voice_caps(rbp_server_t *s,const rbp_audio_caps_t *c) {(void)s;(void)c;}
void rbp_server_set_profile(rbp_server_t *s,const rbp_device_profile_t *p) {(void)s;(void)p;}
void rbp_server_adapter_failed(rbp_server_t *s,const char *r) {(void)s;(void)r;failures++;}
bool rbp_server_voice_wanted(const rbp_server_t *s) {(void)s;return voice_wanted;}
uint32_t rbp_server_voice_capture_session(const rbp_server_t *s) {(void)s;return 1;}
static bool accept_voice;
void rbp_server_on_voice(rbp_server_t *s,const rbp_voice_evt_t *e,uint32_t t) {
    (void)s;(void)t;voice_events[e->type]++;
    /* Mirrors the runtime: the arbiter acquires a free capture on the source
     * edge, so want_voice answers differently after this callback. */
    if(e->type==RBP_VOICE_EVT_SOURCE_BEGIN && accept_voice)voice_wanted=true;
}
void rbp_server_on_voice_state(rbp_server_t *s,uint8_t v,uint8_t i,uint32_t r) {(void)s;(void)v;(void)i;(void)r;}
void rbp_server_on_link(rbp_server_t *s,rbp_link_state_t v,uint32_t c,uint32_t t) {(void)s;(void)v;(void)c;(void)t;}
void rbp_server_on_battery(rbp_server_t *s,uint8_t l,uint8_t c) {(void)s;(void)l;(void)c;}
void rbp_server_on_keys(rbp_server_t *s,const rbp_keys_report_t *r) {(void)s;(void)r;}

/* Public 147-byte legacy model fingerprint; no per-device identifiers. */
static const char map_hex[]=
    "05010906a1018501050719e029e71500250175019508810295017508810195057501050819012905910295017503910195067508152825fe0507192829fe8100050c0901a10185f1150025017501951809b509b609b709cd09e209e509e709e909ea0a52010a53010a54010a55010a83010a8a010a92010a94010a21020a23020a24020a25020a26020a27020a2a028102c0c0";
static uint8_t map[147];
static void setup(rc003_adapter_t *a) {
    failures=writes=reads=searches=0;write_result=0;searched_uuid=0;
    rc003_adapter_init(a,&gatt,NULL,NULL);
    a->protocol_mode_handle=43;a->state=ST_READ_PROTOCOL_MODE;
    a->variant.family=3;a->variant.map_crc=UINT32_C(0x2c56d124);
}
static void reply(rc003_adapter_t *a,const uint8_t *v,uint16_t n) {
    rbp_gatt_evt_t e={.type=RBP_GATT_EVT_READ_RSP,.value=v,.len=n,.proc_complete=true};
    rc003_adapter_on_gatt(a,&e);
}
static void empty_mode(rc003_adapter_t *a) {
    reply(a,NULL,0);
    assert(writes==1 && reads==1 && a->state==ST_VERIFY_PROTOCOL_MODE);
    reply(a,NULL,0);
    assert(a->protocol_mode_unverified && !a->ready && !a->voice_ready);
}
static void read_map(rc003_adapter_t *a) {
    uint8_t declaration[]={2,45,0};
    rbp_gatt_evt_t e={.type=RBP_GATT_EVT_CHARS_FOUND,.value=declaration,.len=3};
    rc003_adapter_on_gatt(a,&e);
    e.type=RBP_GATT_EVT_PROC_DONE;rc003_adapter_on_gatt(a,&e);
    assert(a->state==ST_READ_MAP);
    reply(a,map,sizeof map);
}
/* Measured Chromecast G9N9N map: 2 input reports, array usages, no Boot shape. */
static const uint8_t g9n9n_map[]={
0x05,0x01,0x09,0x06,0xa1,0x01,0x85,0x01,0x05,0x07,0x09,0x80,0x09,0x81,0x15,0x01,
0x25,0x02,0x75,0x08,0x95,0x06,0x81,0x00,0xc0,0x05,0x0c,0x09,0x01,0xa1,0x01,0x85,
0x02,0x09,0x42,0x09,0x43,0x09,0x44,0x09,0x45,0x09,0x41,0x0a,0x24,0x02,0x0a,0x23,
0x02,0x0a,0x21,0x02,0x09,0xe2,0x09,0x77,0x09,0x78,0x09,0x30,0x0a,0x86,0x01,0x15,
0x01,0x25,0x0f,0x75,0x08,0x95,0x02,0x81,0x00,0xc0};
static void read_g9n9n_map(rc003_adapter_t *a) {
    uint8_t declaration[]={2,45,0};
    rbp_gatt_evt_t e={.type=RBP_GATT_EVT_CHARS_FOUND,.value=declaration,.len=3};
    rc003_adapter_on_gatt(a,&e);
    e.type=RBP_GATT_EVT_PROC_DONE;rc003_adapter_on_gatt(a,&e);
    assert(a->state==ST_READ_MAP);
    reply(a,g9n9n_map,sizeof g9n9n_map);
}
static bool resolve_legacy(rc003_adapter_t *a,uint32_t crc) {
    assert(crc==UINT32_C(0x2c56d124));
    a->variant.family=3;a->variant.map_crc=crc;return true;
}
/* Hold-to-talk ATVV session: the ctl stream start is the only press evidence. */
static void atvv_ready(rc003_adapter_t *a) {
    a->state=ST_DONE;a->ready=true;a->atvv_present=true;
    a->atvv_ctl_handle=44;a->atvv_tx_handle=45;a->atvv_audio_handle=46;
    a->atvv.caps_valid=true;a->atvv.caps.codecs=2;a->atvv.caps.interaction=3;
    a->atvv.caps.frame_size=240;a->atvv.requested_interaction=3;
}
static void ctl_notify(rc003_adapter_t *a,const uint8_t *v,uint16_t n) {
    rbp_gatt_evt_t e={.type=RBP_GATT_EVT_NOTIFY,.handle=44,.value=v,.len=n};
    rc003_adapter_on_gatt(a,&e);
}
static void audio_notify(rc003_adapter_t *a,const uint8_t *v,uint16_t n) {
    rbp_gatt_evt_t e={.type=RBP_GATT_EVT_NOTIFY,.handle=46,.value=v,.len=n};
    rc003_adapter_on_gatt(a,&e);
}
#include "legacy_discovery_test.inc"
int main(void) {
    for(unsigned i=0;i<sizeof map;i++) {
        unsigned v;assert(sscanf(map_hex+2*i,"%2x",&v)==1);map[i]=(uint8_t)v;
    }
    assert(rbp_crc32c(map,sizeof map)==UINT32_C(0x2c56d124));
    rc003_adapter_t a;uint8_t report=1,boot=0,bad=2,extra[]={1,0};
    uint8_t start[]={0x04,0x03,0x02,0x14};
    setup(&a);reply(&a,&report,1);
    assert(!writes && !failures && a.state==ST_FIND_MAP_CHAR);
    setup(&a);reply(&a,&boot,1);reply(&a,&report,1);
    assert(writes==1 && !failures && !a.protocol_mode_unverified && a.state==ST_FIND_MAP_CHAR);
    setup(&a);reply(&a,NULL,0);reply(&a,&report,1);
    assert(writes==1 && !failures && !a.protocol_mode_unverified && a.protocol_mode_value==1);
    /* Non-conforming Protocol Mode values are recorded, not fatal: the Report
     * Map still defines the report contract (Chromecast G9N9N stores 16 bits). */
    setup(&a);reply(&a,&bad,1);
    assert(!failures && !writes && a.state==ST_FIND_MAP_CHAR && a.protocol_mode_value==2);
    setup(&a);reply(&a,extra,2);
    assert(!failures && !writes && a.state==ST_FIND_MAP_CHAR && a.protocol_mode_length==2);
    setup(&a);reply(&a,NULL,1);
    assert(!failures && !writes && a.state==ST_FIND_MAP_CHAR);
    setup(&a);reply(&a,&boot,1);reply(&a,&boot,1);assert(failures==1);

    setup(&a);empty_mode(&a);read_map(&a);
    assert(!failures && a.state==ST_ENUM_REPORT_CHARS && a.legacy.selected);
    assert(searched_uuid==RBP_UUID16_HID_REPORT && a.protocol_mode_length==0);
    setup(&a);a.variant.family=0;a.variant.map_crc=0;a.variant.resolve=resolve_legacy;
    empty_mode(&a);read_map(&a);assert(!failures && a.legacy.selected);
    /* A declared map fixes the report contract even when Protocol Mode is
     * unreadable; admission no longer depends on the mode byte alone. */
    setup(&a);a.variant.family=1;empty_mode(&a);read_map(&a);
    assert(!failures && a.state==ST_ENUM_REPORT_CHARS && a.map.input_count);
    setup(&a);a.variant.family=0;a.variant.map_crc=0;empty_mode(&a);read_map(&a);assert(failures==1);
    setup(&a);empty_mode(&a);map[10]^=1;read_map(&a);map[10]^=1;assert(failures==1);

    setup(&a);a.restoring=true;a.legacy.selected=true;a.bat_value_handle=16;
    a.map_len=sizeof map;memcpy(a.map_buf,map,sizeof map);
    empty_mode(&a);assert(!failures && a.state==ST_READ_BATTERY);
    setup(&a);a.restoring=true;a.variant.family=1;empty_mode(&a);assert(failures==1);
    setup(&a);write_result=-1;reply(&a,NULL,0);assert(failures==1 && !reads);
    setup(&a);write_result=RBP_GATT_RETRY;reply(&a,NULL,0);
    assert(!failures && a.state==ST_SET_PROTOCOL_MODE && !reads);
    write_result=0;begin_next(&a,100);reply(&a,&report,1);
    assert(!failures && writes==2 && reads==1 && a.state==ST_FIND_MAP_CHAR);
    /* A host may keep Protocol Mode write-only and still send report-protocol
     * payloads; a declared map that covers its inputs is authoritative. */
    setup(&a);a.variant.family=1;a.variant.map_crc=UINT32_C(0xfd155517);
    empty_mode(&a);read_g9n9n_map(&a);
    assert(!failures && a.state==ST_ENUM_REPORT_CHARS && a.map.input_count==2);
    /* A hold-to-talk stream arrives before any press: the source edge must be
     * offered first, or the arbiter never grants the capture and every frame
     * is dropped by the ownership check below it. */
    setup(&a);atvv_ready(&a);voice_wanted=false;accept_voice=true;
    voice_events[RBP_VOICE_EVT_SOURCE_BEGIN]=0;
    ctl_notify(&a,start,4);
    assert(a.atvv.stream_active && !a.atvv.rejected_stream);
    assert(voice_events[RBP_VOICE_EVT_SOURCE_BEGIN]==1);
    /* A stream the arbiter keeps refusing is still stopped. */
    setup(&a);atvv_ready(&a);voice_wanted=false;accept_voice=false;
    ctl_notify(&a,start,4);
    assert(a.atvv.stream_active && a.atvv.rejected_stream);
    assert(a.atvv.closing || a.atvv.close_queued);
    /* Interaction 0 (host opens the mic) keeps its established order. */
    setup(&a);atvv_ready(&a);a.atvv.caps.interaction=0;
    a.atvv.requested_interaction=0;voice_wanted=true;accept_voice=true;
    uint8_t zero_start[]={0x04,0x00,0x02,0x00};
    voice_events[RBP_VOICE_EVT_SOURCE_BEGIN]=0;
    ctl_notify(&a,zero_start,4);
    assert(a.atvv.stream_active && !a.atvv.rejected_stream);
    assert(voice_events[RBP_VOICE_EVT_SOURCE_BEGIN]==1);
    /* Frames are the take: a stream never idles waiting for AUDIO_SYNC, and a
     * SYNC carrying extra data is accepted instead of aborting the capture. */
    setup(&a);atvv_ready(&a);voice_wanted=false;accept_voice=true;
    voice_events[RBP_VOICE_EVT_START]=0;voice_events[RBP_VOICE_EVT_ENCODED]=0;
    ctl_notify(&a,start,4);
    assert(a.atvv.stream_active && a.atvv.decoder_ready && !a.atvv.waiting_sync);
    uint8_t pcm[240]={0};
    audio_notify(&a,pcm,sizeof pcm);
    assert(voice_events[RBP_VOICE_EVT_START]==1);
    assert(voice_events[RBP_VOICE_EVT_ENCODED]==1 && !failures);
    uint8_t sync[]={0x0a,0x02,0x00,0x01,0x00,0x00,0x28,0x00};
    ctl_notify(&a,sync,sizeof sync);
    assert(!failures && a.atvv.stream_active && a.atvv.saw_sync);
    audio_notify(&a,pcm,sizeof pcm);
    assert(voice_events[RBP_VOICE_EVT_ENCODED]==2 && !failures);
    test_legacy_discovery();
    puts("Protocol Mode regression tests passed (normal, legacy, rejection, restore, retry).");
    return 0;
}
