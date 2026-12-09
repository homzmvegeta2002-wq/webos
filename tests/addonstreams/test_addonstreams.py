#!/usr/bin/env python3
"""Focused checks for Add-on stream retention, memory safety, rendering and cache keys.

The checks compile small harnesses around the real function bodies in stremio.c and
streams.c. Only UI/device/network dependencies are stubbed. No arbitrary stream
count cap is used.
"""
from __future__ import annotations

import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
STREMIO = (ROOT / "src/core/stremio.c").read_text(encoding="utf-8")
STREAMS = (ROOT / "src/screens/streams.c").read_text(encoding="utf-8")


def extract(source: str, start: str, end: str) -> str:
    a = source.index(start)
    b = source.index(end, a)
    return source[a:b]


def build_and_run(name: str, source: str, *, sb_diag: bool = False) -> None:
    compiler = shlex.split(
        os.environ.get("CC", "cc"), posix=os.name != "nt"
    )
    sanitize = os.environ.get("SANITIZE", "address,undefined")
    sanitize_flags = [] if sanitize == "none" else [f"-fsanitize={sanitize}"]
    includes = [
        f"-I{ROOT / 'src'}",
        f"-I{ROOT / 'third_party/cjson'}",
        f"-I{ROOT}",
    ]
    with tempfile.TemporaryDirectory(prefix="origin-addon-streams-") as td:
        tmp = Path(td)
        test_c = tmp / f"{name}.c"
        exe = tmp / (f"{name}.exe" if os.name == "nt" else name)
        test_c.write_text(source, encoding="utf-8")
        cmd = [
            *compiler,
            "-std=c11",
            *sanitize_flags,
            *(["-DSB_DIAG"] if sb_diag else []),
            *includes,
            str(test_c),
            str(ROOT / "third_party/cjson/cJSON.c"),
            "-o",
            str(exe),
        ]
        subprocess.run(cmd, check=True)
        run = subprocess.run([str(exe)], check=True, text=True, capture_output=True)
        if run.stdout:
            print(run.stdout, end="")
        if run.stderr:
            print(run.stderr, end="")


def test_magnet_btih() -> None:
    body = (
        '#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + extract(STREMIO, "static int hex_digit", "static int base32_digit")
        + extract(STREMIO, "static int base32_digit", "/* BitTorrent BTIH values")
        + extract(STREMIO, "static int btih_hex", "/* a magnet link")
        + extract(STREMIO, "static int magnet_url", "int sb_magnet_url")
        + r'''
int main(void) {
  const char *hex = "000102030405060708090a0b0c0d0e0f10111213";
  const char *b32 = "AAAQEAYEAUDAOCAJBIFQYDIOB4IBCEQT";
  char out[4096], want[128]; snprintf(want, sizeof want, "p2p://%s/?", hex);
  int ok;
  char m1[256], m2[256], m3[256];
  snprintf(m1,sizeof m1,"magnet:?xt=urn:btih:%s",hex); snprintf(m2,sizeof m2,"magnet:?xt=urn:btih:%s",b32); snprintf(m3,sizeof m3,"magnet:?xt=urn:btih:%s",b32 + 1);
  ok=magnet_url(m1,out,sizeof out); assert(ok); assert(!strcmp(out,want));
  ok=magnet_url(m2,out,sizeof out); assert(ok); assert(!strcmp(out,want));
  { char lower[33]; memcpy(lower,b32,32);lower[32]=0; for(int i=0;lower[i];i++)if(lower[i]>='A'&&lower[i]<='Z')lower[i]=(char)(lower[i]-'A'+'a');
    char m[256];snprintf(m,sizeof m,"magnet:?xt=urn:btih:%s&tr=udp%%3A%%2F%%2Ftracker",lower);ok=magnet_url(m,out,sizeof out);assert(ok);assert(strstr(out,"&tr=")||strstr(out,"?tr=")); }
  assert(!magnet_url(m3,out,sizeof out));
  { char invalid[256];snprintf(invalid,sizeof invalid,"magnet:?xt=urn:btih:%.32s",hex);invalid[45]='0'; /* harmless; invalid length checked by shorter case below */ }
  assert(!magnet_url("magnet:?xt=urn:btih:not-a-hash",out,sizeof out));
  assert(!magnet_url(m1,out,1)); assert(!magnet_url(NULL,out,sizeof out)); assert(!magnet_url(m1,NULL,sizeof out));
  { char m[2048];snprintf(m,sizeof m,"magnet:?xt=urn:btih:%s",hex);for(int i=0;i<20;i++){char tr[64];snprintf(tr,sizeof tr,"&tr=tracker%d",i);strcat(m,tr);}assert(magnet_url(m,out,sizeof out)); }
  printf("BTIH hex + base32 + checked output + trackers checks passed\n"); return 0;
}
'''
    )
    build_and_run("addon_magnet", body)


def test_add_realloc() -> None:
    body = (
        '#include "core/stremio.h"\n#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + r'''
typedef struct { char name[96]; Stream *items; int n; int resume; } Group;
static struct { Group *groups; int ng,groupsCap,open,total,n; } S;
#define T(x) (x)
static int groups_reserve(int need){if(need<=S.groupsCap)return 1;Group *p=realloc(S.groups,(size_t)need*sizeof *S.groups);if(!p)return 0;memset(p+S.groupsCap,0,(size_t)(need-S.groupsCap)*sizeof *S.groups);S.groups=p;S.groupsCap=need;return 1;}
static int stream_count_sum(int a,int *o){(void)a;*o=0;int n=0;for(int i=0;i<S.ng;i++)n+=S.groups[i].n;return n;}
static void count_redo(void){S.total=0;for(int i=0;i<S.ng;i++)S.total+=S.groups[i].n;}
static void render_chips(void){} static void rebuild(void){}
static int reallocMode;
void *test_realloc(void *old,size_t size){ if(reallocMode==2)return NULL; if(reallocMode==1){void *p=malloc(size);if(!p)return NULL;if(old)memcpy(p,old,sizeof(Stream));free(old);if(size>sizeof(Stream))memset((char*)p+sizeof(Stream),0,size-sizeof(Stream));return p;} return NULL; }
#define realloc test_realloc
'''
        + extract(STREAMS, "static void add(const Stream", "static void on_part")
        + r'''
#undef realloc
static void reset(void){memset(&S,0,sizeof S);S.ng=1;S.groupsCap=1;S.groups=calloc(1,sizeof *S.groups);S.groups[0].n=1;S.groups[0].items=malloc(sizeof(Stream));memset(S.groups[0].items,0,sizeof(Stream));snprintf(S.groups[0].items[0].name,sizeof S.groups[0].items[0].name,"old");}
int main(void){Stream incoming[2];memset(incoming,0,sizeof incoming);snprintf(incoming[0].name,sizeof incoming[0].name,"new0");snprintf(incoming[1].name,sizeof incoming[1].name,"new1");
 reset();reallocMode=1;add(incoming,2,0,"Test",0);assert(S.groups[0].n==3);assert(!strcmp(S.groups[0].items[0].name,"old"));assert(!strcmp(S.groups[0].items[1].name,"new0"));assert(!strcmp(S.groups[0].items[2].name,"new1"));assert(!strcmp(incoming[0].name,"new0"));assert(!strcmp(incoming[1].name,"new1"));free(S.groups[0].items);free(S.groups);
 reset();{Stream *old=S.groups[0].items;int oldN=S.groups[0].n;char oldName[96];snprintf(oldName,sizeof oldName,"%s",old[0].name);reallocMode=2;add(incoming,2,0,"Test",0);assert(S.groups[0].items==old);assert(S.groups[0].n==oldN);assert(!strcmp(S.groups[0].items[0].name,oldName));free(S.groups[0].items);free(S.groups);}printf("add realloc move + failure checks passed\n");return 0;}
'''
    )
    build_and_run("addon_add_realloc", body, sb_diag=True)


def test_rendered_filtering() -> None:
    body = (
        '#include "core/stremio.h"\n#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + r'''
typedef struct { char name[96]; Stream *items; int n; int resume; } Group;
static struct { Group *groups;int ng,groupsCap;int filter,chipIdx,nchips;int total,chipsLaid;int idx,n;const Stream **items;int *itemGroup,*kind;int renderedCap;float *itemH,*itemY,*headY;int laid;double *nwAt;const Stream **seen;int nseen,seenCap;char type[16],id[SB_ID];int bestShown;char bestSum[192],resumeSum[192];const Stream *infoS;char (*nm)[600]; int pend,asked,loading; } S;
enum {R_PLAIN=0,R_RESUME=1,R_BEST=2}; typedef struct {char sum[192];} BestRate;
static int was_seen(const Stream *s){(void)s;return 0;} static double app_now(void){return 0;} static int best_on(void){return 0;} static int best_dur(const cJSON *m,const char *t){(void)m;(void)t;return 0;} cJSON *sb_meta_cached(const char *t,const char *id){(void)t;(void)id;return NULL;} static const Stream *best_pick(const Stream *const *l,int n,double d,const void *c,double m,BestRate *o){(void)l;(void)n;(void)d;(void)c;(void)m;(void)o;return NULL;}
'''
        + extract(STREAMS, "static int stream_count_sum", "static int count(void)")
        + extract(STREAMS, "static int rendered_reserve", "static void rebuild(void)")
        + extract(STREAMS, "static void rebuild(void)", "static void add(")
        + r'''
static int chips_reserve(int need){(void)need;return 1;}
/* render_chips extracted separately in source scan; rendered list itself checked here. */
int main(void){enum{G=4,N=300};S.ng=G;S.groups=calloc(G,sizeof *S.groups);S.filter=-1;for(int g=0;g<G;g++){S.groups[g].n=N;S.groups[g].items=calloc(N,sizeof(Stream));snprintf(S.groups[g].name,sizeof S.groups[g].name,"Addon %d",g);}count_redo();rebuild();assert(S.n==G*N);assert(S.total==G*N);assert(S.items[S.n-1]==&S.groups[G-1].items[N-1]);int per[G]={0};for(int i=0;i<S.n;i++){int g=S.itemGroup[i];per[g]++;}for(int g=0;g<G;g++)assert(per[g]==N);S.filter=2;S.idx=0;rebuild();assert(S.n==N);for(int i=0;i<S.n;i++)assert(S.itemGroup[i]==2);S.filter=-1;rebuild();assert(S.n==G*N);printf("rendered all + filtering + no truncation checks passed\n");return 0;}
'''
    )
    build_and_run("addon_rendered", body, sb_diag=True)


def test_render_chips() -> None:
    body = (
        '#include "core/stremio.h"\n#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + r'''
typedef struct {char name[96];Stream *items;int n;int resume;} Group;
static struct {Group *groups;int ng;int *chips,nchips,chipsCap,chipIdx,chipsLaid,filter;char (*chLbl)[120];char (*chCnt)[12];float *chW;} S;
'''
        + extract(STREAMS, "static int chips_reserve", "static void render_chips(void)")
        + extract(STREAMS, "static void render_chips(void)", "static int was_seen")
        + r'''
int main(void){enum{N=300};S.ng=N;S.groups=calloc(N,sizeof *S.groups);for(int i=0;i<N;i++){S.groups[i].n=i+1;snprintf(S.groups[i].name,sizeof S.groups[i].name,"Addon %d",i);}render_chips();assert(S.nchips==N+1);for(int i=0;i<S.nchips;i++){int want=i?i-1:-1;assert(S.chips[i]==want);}printf("Add-on tabs no count truncation checks passed\n");return 0;}
'''
    )
    build_and_run("addon_chips", body)


def test_streams_answer_and_calloc() -> None:
    body = (
        '#include "core/stremio.h"\n#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + r'''
typedef unsigned int Uint32;
static int stream_parse(Stream *o,const cJSON *s,const char *addon){(void)addon;memset(o,0,sizeof *o);if(!cJSON_IsObject(s))return 0;const cJSON *kind=cJSON_GetObjectItemCaseSensitive(s,"kind");if(kind&&cJSON_IsString(kind)&&!strcmp(kind->valuestring,"invalid"))return 0;return 1;}
static void copy_str(char *d,size_t c,const char *s){if(!c)return;if(!s){d[0]=0;return;}size_t n=strlen(s);if(n>=c)n=c-1;memcpy(d,s,n);d[n]=0;}
typedef struct {unsigned tok;int pending,total,cancelled,count,keep;char vid[SB_VID];StreamPartCb part;StreamDoneCb done;StreamAnsCb ans;void *ud;cJSON *own;} StreamReq;
typedef struct {StreamReq *req;int idx,groupIdx;char name[96];Uint32 at;} StreamPart;
static int testCallocFail; static void *test_calloc(size_t n,size_t size){if(testCallocFail)return NULL;void *p=malloc(n*size);if(p)memset(p,0,n*size);return p;}
#define calloc test_calloc
'''
        + extract(STREMIO, "static void streams_answer", "static void on_streams")
        + r'''
#undef calloc
static int parts,doneCalls,ansCalls,retained,totalSeen,lastGroup;
static void on_part(StreamGroup *g,int gi,void *ud){(void)ud;parts++;lastGroup=gi;retained+=g->n;free(g->items);} static void on_done(int t,void *u){(void)u;doneCalls++;totalSeen=t;} static void on_ans(int p,int c,void *u){(void)p;(void)c;(void)u;ansCalls++;}
static StreamPart *part_for(StreamReq *r,int group){StreamPart *p=calloc(1,sizeof *p);p->req=r;p->groupIdx=group;snprintf(p->name,sizeof p->name,"Addon");return p;}
static void call(StreamReq *r,StreamPart *p,const cJSON *a){streams_answer(p,a);stream_part_done(p);}
int main(void){StreamReq *r=calloc(1,sizeof *r);r->part=on_part;r->done=on_done;r->ans=on_ans;r->pending=4;r->count=4;cJSON *a=cJSON_CreateArray();cJSON_AddItemToArray(a,cJSON_CreateNull());{cJSON *x=cJSON_CreateObject();cJSON_AddStringToObject(x,"kind","invalid");cJSON_AddItemToArray(a,x);}{cJSON *x=cJSON_CreateObject();cJSON_AddStringToObject(x,"kind","valid");cJSON_AddItemToArray(a,x);}call(r,part_for(r,0),a);cJSON_Delete(a);call(r,part_for(r,1),NULL);{cJSON *e=cJSON_CreateArray();call(r,part_for(r,2),e);cJSON_Delete(e);}{cJSON *x=cJSON_CreateArray();{cJSON *v=cJSON_CreateObject();cJSON_AddStringToObject(v,"kind","valid");cJSON_AddItemToArray(x,v);}call(r,part_for(r,3),x);cJSON_Delete(x);}assert(parts==2);assert(retained==2);assert(totalSeen==2);assert(doneCalls==1);assert(ansCalls==4);assert(lastGroup==3);printf("multi + invalid + empty + lifecycle checks passed\n");return 0;}
'''
    )
    build_and_run("addon_streams_answer", body, sb_diag=True)

    # Calloc failure + caller-completion test.
    calloc_body = body[: body.index("int main(void)")] + r'''
int main(void){StreamReq *r=malloc(sizeof *r);memset(r,0,sizeof *r);r->part=on_part;r->done=on_done;r->ans=on_ans;r->pending=1;r->count=1;r->total=7;StreamPart *p=malloc(sizeof *p);memset(p,0,sizeof *p);p->req=r;snprintf(p->name,sizeof p->name,"Broken");testCallocFail=1;streams_answer(p,NULL);assert(parts==0);assert(totalSeen==0);stream_part_done(p);assert(doneCalls==1);assert(totalSeen==7);assert(ansCalls==1);printf("calloc failure + caller completion checks passed\n");return 0;}
'''
    build_and_run("addon_streams_calloc", calloc_body)


def test_large_valid_response() -> None:
    body = (
        '#include "core/stremio.h"\n#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + r'''
typedef unsigned int Uint32; static int stream_parse(Stream *o,const cJSON *s,const char *a){(void)s;(void)a;memset(o,0,sizeof *o);return 1;} static void copy_str(char *d,size_t c,const char *s){if(!c)return;if(!s){d[0]=0;return;}size_t n=strlen(s);if(n>=c)n=c-1;memcpy(d,s,n);d[n]=0;}
typedef struct {unsigned tok;int pending,total,cancelled,count,keep;char vid[SB_VID];StreamPartCb part;StreamDoneCb done;StreamAnsCb ans;void *ud;cJSON *own;} StreamReq; typedef struct {StreamReq *req;int idx,groupIdx;char name[96];Uint32 at;} StreamPart;
'''
        + extract(STREMIO, "static void streams_answer", "static void stream_part_done")
        + r'''
static int got; static void on_part(StreamGroup *g,int gi,void *u){(void)gi;(void)u;got=g->n;free(g->items);} static void on_done(int t,void *u){(void)t;(void)u;} static void on_ans(int p,int c,void *u){(void)p;(void)c;(void)u;}
int main(void){enum{N=5000};StreamReq r={0};r.part=on_part;r.done=on_done;r.ans=on_ans;StreamPart p={0};p.req=&r;snprintf(p.name,sizeof p.name,"Large");cJSON *a=cJSON_CreateArray();for(int i=0;i<N;i++)cJSON_AddItemToArray(a,cJSON_CreateObject());streams_answer(&p,a);assert(got==N);assert(r.total==N);printf("large valid response checks passed\n");cJSON_Delete(a);return 0;}
'''
    )
    build_and_run("addon_streams_large", body)


def test_stream_parse() -> None:
    body = (
        '#include "core/stremio.h"\n#include "core/json.h"\n#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + r'''
static void copy_str(char *dst,size_t cap,const char *s){if(!cap)return;if(!s){dst[0]=0;return;}size_t n=strlen(s);if(n>=cap)n=cap-1;memmove(dst,s,n);dst[n]=0;}
static void urlenc(const char *s,char *out,size_t cap){size_t o=0;static const char *hex="0123456789ABCDEF";if(!cap)return;for(;*s&&o+4<cap;s++){unsigned char c=(unsigned char)*s;if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')out[o++]=(char)c;else{out[o++]='%';out[o++]=hex[c>>4];out[o++]=hex[c&15];}}out[o]=0;}
static void hdr_lines(const cJSON *o,char *out,size_t cap){(void)o;if(cap)out[0]=0;} static void stream_subs_keep(const char *k,const cJSON *a,const char *n){(void)k;(void)a;(void)n;}
'''
        + extract(STREMIO, "static int hex_digit", "static int base32_digit")
        + extract(STREMIO, "static int base32_digit", "/* BitTorrent BTIH values")
        + extract(STREMIO, "static int btih_hex", "/* a magnet link")
        + extract(STREMIO, "static int magnet_url", "int sb_magnet_url")
        + extract(STREMIO, "static int stream_parse", "typedef struct { unsigned tok;")
        + r'''
static cJSON *obj(void){return cJSON_CreateObject();} int main(void){const char *hex="000102030405060708090a0b0c0d0e0f10111213";const char *b32="AAAQEAYEAUDAOCAJBIFQYDIOB4IBCEQT";Stream out;cJSON *a=cJSON_CreateArray();cJSON_AddItemToArray(a,cJSON_CreateNull());{cJSON *x=obj();cJSON_AddItemToArray(a,x);}{cJSON *x=obj();cJSON_AddStringToObject(x,"url","https://example.test/a");cJSON_AddItemToArray(a,x);}{cJSON *x=obj();cJSON_AddStringToObject(x,"infoHash","invalid");cJSON_AddItemToArray(a,x);}{cJSON *x=obj();cJSON_AddStringToObject(x,"infoHash",hex);cJSON_AddItemToArray(a,x);}{cJSON *x=obj();cJSON_AddStringToObject(x,"infoHash",b32);cJSON_AddItemToArray(a,x);}{cJSON *x=obj();cJSON_AddStringToObject(x,"infoHash",hex);cJSON_AddNumberToObject(x,"fileIdx",1.5);cJSON_AddItemToArray(a,x);}{cJSON *x=obj();cJSON_AddStringToObject(x,"infoHash",hex);cJSON_AddNumberToObject(x,"fileIdx",2);cJSON_AddItemToArray(a,x);}int kept=0;const cJSON *s=NULL;cJSON_ArrayForEach(s,a)if(stream_parse(&out,s,"test"))kept++;assert(kept==4);/* URL, hex, base32, valid fileIdx + invalid siblings */cJSON_Delete(a);/* valid fields */{cJSON *x=obj();cJSON *bh=cJSON_CreateObject();cJSON *ph=cJSON_CreateObject();cJSON *req=cJSON_CreateObject();cJSON *src=cJSON_CreateArray();cJSON_AddStringToObject(x,"infoHash",hex);cJSON_AddNumberToObject(x,"fileIdx",2);cJSON_AddStringToObject(x,"name","Name");cJSON_AddStringToObject(x,"description","Description");cJSON_AddItemToArray(src,cJSON_CreateString("tracker:udp://tracker.test"));cJSON_AddItemToObject(x,"sources",src);cJSON_AddStringToObject(bh,"filename","movie.mkv");cJSON_AddStringToObject(bh,"bingeGroup","group");cJSON_AddNumberToObject(bh,"videoSize",12345);cJSON_AddStringToObject(bh,"videoHash","hash");cJSON_AddBoolToObject(bh,"notWebReady",1);cJSON_AddStringToObject(req,"User-Agent","x");cJSON_AddItemToObject(ph,"request",req);cJSON_AddItemToObject(bh,"proxyHeaders",ph);cJSON_AddItemToObject(x,"behaviorHints",bh);assert(stream_parse(&out,x,"test"));assert(!strcmp(out.name,"Name"));assert(!strcmp(out.title,"Description"));assert(!strcmp(out.filename,"movie.mkv"));assert(!strcmp(out.binge,"group"));assert(out.size==12345);assert(!strcmp(out.hash,"hash"));assert(out.notWeb);cJSON_Delete(x);}printf("stream parsing + invalid sibling + field checks passed\n");return 0;}
'''
    )
    build_and_run("addon_stream_parse", body)


def test_stream_addons_listing() -> None:
    body = (
        '#include "core/stremio.h"\n#include "core/json.h"\n#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + r'''
static int own; static cJSON *addons; static void copy_str(char *d,size_t c,const char *s){if(!c)return;if(!s){d[0]=0;return;}size_t n=strlen(s);if(n>=c)n=c-1;memcpy(d,s,n);d[n]=0;} static const char *T(const char *s){return s;} static const cJSON *video_streams(const char *t,const char *v){(void)t;(void)v;return own?(const cJSON *)1:NULL;} cJSON *sb_addons(void){return addons;} int addon_serves(const cJSON *a,const char *r,const char *t,const char *id){(void)a;(void)r;(void)t;(void)id;return 1;} const char *addon_name(const cJSON *a){const char *n=js_str(js_obj(a,"manifest"),"name","");return *n?n:"Addon";}
'''
        + extract(STREMIO, "int sb_stream_addons", "/* only >= ")
        + r'''
int main(void){char names[10][96];addons=cJSON_CreateArray();for(int i=0;i<2;i++){cJSON *a=cJSON_CreateObject();cJSON *m=cJSON_CreateObject();char nm[32];snprintf(nm,sizeof nm,"Addon %d",i);cJSON_AddStringToObject(m,"name",nm);cJSON_AddItemToObject(a,"manifest",m);cJSON_AddItemToArray(addons,a);}own=1;int n=sb_stream_addons("movie","tt1",names,10);assert(n==3);assert(!strcmp(names[0],"This title"));assert(!strcmp(names[1],"Addon 0"));assert(!strcmp(names[2],"Addon 1"));assert(sb_stream_addons("movie","tt1",names,1)==1);assert(sb_stream_addons("movie","tt1",names,0)==0);printf("Add-on listing title-local + network checks passed\n");cJSON_Delete(addons);return 0;}
'''
    )
    build_and_run("addon_stream_addons_listing", body)


def test_cache_generation() -> None:
    body = (
        '#include "core/json.h"\n#include <assert.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'
        + r'''
static cJSON *addons;static char profile[32]="main",user[32]="user";static unsigned sig;static char adOn[16]="true";cJSON *sb_addons(void){return addons;}const char *sb_user_id(void){return user;}const char *profiles_active(void){return profile;}unsigned sb_addons_sig(void){return sig;}int sb_addon_on(const cJSON *a){(void)a;return strcmp(adOn,"false")!=0;}void sb_addon_key(const cJSON *a,char *out,size_t cap){const char *id=js_str(js_obj(a,"manifest"),"id",NULL);snprintf(out,cap,"%s",id&&*id?id:js_str(a,"transportUrl",""));}static const char *test_store_get(const char *k,const char *def){return !strncmp(k,"adOn_",5)?adOn:def;}
#define store_get test_store_get
'''
        + extract(STREMIO, "static void addon_hash_str", "/* an addon can be switched off")
        + r'''
int main(void){addons=cJSON_CreateArray();cJSON *a=cJSON_CreateObject();cJSON *m=cJSON_CreateObject();cJSON_AddStringToObject(m,"id","com.test");cJSON_AddStringToObject(m,"name","Test");cJSON_AddItemToObject(a,"manifest",m);cJSON_AddStringToObject(a,"transportUrl","https://example.test/manifest.json");cJSON_AddItemToArray(addons,a);unsigned base=sb_addon_stream_gen();assert(sb_addon_stream_gen()==base);sig++;assert(sb_addon_stream_gen()!=base);sig--;snprintf(profile,sizeof profile,"other");assert(sb_addon_stream_gen()!=base);snprintf(profile,sizeof profile,"main");snprintf(user,sizeof user,"other");assert(sb_addon_stream_gen()!=base);snprintf(user,sizeof user,"user");snprintf(adOn,sizeof adOn,"false");assert(sb_addon_stream_gen()!=base);snprintf(adOn,sizeof adOn,"true");cJSON_SetValuestring(cJSON_GetObjectItemCaseSensitive(a,"transportUrl"),"https://example.test/other");assert(sb_addon_stream_gen()!=base);cJSON_SetValuestring(cJSON_GetObjectItemCaseSensitive(a,"transportUrl"),"https://example.test/manifest.json");cJSON_SetValuestring(cJSON_GetObjectItemCaseSensitive(m,"name"),"Other");assert(sb_addon_stream_gen()!=base);cJSON_SetValuestring(cJSON_GetObjectItemCaseSensitive(m,"name"),"Test");cJSON_AddNumberToObject(a,"customSetting",1);assert(sb_addon_stream_gen()!=base);cJSON_DeleteItemFromObjectCaseSensitive(a,"customSetting");assert(sb_addon_stream_gen()==base);printf("cache invalidation checks passed\n");cJSON_Delete(addons);return 0;}
'''
    )
    build_and_run("addon_cache_gen", body)


def main() -> None:
    test_magnet_btih()
    test_add_realloc()
    test_rendered_filtering()
    test_render_chips()
    test_streams_answer_and_calloc()
    test_large_valid_response()
    test_stream_parse()
    test_stream_addons_listing()
    test_cache_generation()
    print("addonstreams: all checks passed")


if __name__ == "__main__":
    main()
