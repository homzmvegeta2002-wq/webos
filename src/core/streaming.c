#include "core/streaming.h"
#include "core/json.h"
#include "core/net.h"
#include "core/store.h"
#include "core/tmdb.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SB_STREAMING_LIMIT 24
#define SB_STREAMING_RESOLVE_LIMIT 96
#define SB_STREAMING_MAX_HTTP 6
#define SB_STREAMING_WORKERS 6
#define SB_STREAMING_TTL_SEC 21600
#define SB_STREAMING_PROVIDER_TTL_SEC 604800
#define SB_STREAMING_IMDB_TTL_SEC 2592000
#define SB_STREAMING_CACHE_VERSION "v2"
#define SB_STREAMING_IMG "https://image.tmdb.org/t/p/w500"
#define SB_STREAMING_BG_IMG "https://image.tmdb.org/t/p/w780"

typedef struct {
  const char *name, *slug, *logo;
  int movie[4], tv[4];
  float uv[4];      /* measured visible-logo bounds (u0,v0,u1,v1) inside the square tile: contain-fit these, not the canvas */
} Service;

/* Provider IDs and transparent logo paths verified live against TMDB /watch/providers/{movie,tv}. */
static const Service SERVICES[SB_STREAMING_SERVICES] = {
  { "Netflix", "netflix", "https://image.tmdb.org/t/p/w500/rK1KljqmbvO9HQa1PBFLILWah72.png", { 8, 1796, 0, 0 }, { 8, 1796, 0, 0 } , {0.302,0.146,0.7,0.856} },
  { "Prime Video", "prime-video", "https://image.tmdb.org/t/p/w500/gMZdpavHmxFNnLpMHwVxfqeux2g.png", { 9, 119, 0, 0 }, { 9, 119, 0, 0 } , {0.136,0.136,0.866,0.866} },
  { "Disney+", "disney-plus", "https://image.tmdb.org/t/p/w500/5eZ872CghnHFLB1j8grszbrx0dx.png", { 337, 0, 0, 0 }, { 337, 0, 0, 0 } , {0.034,0.218,0.964,0.736} },
  { "HBO Max", "hbo-max", "https://image.tmdb.org/t/p/w500/skypuy7SXuugIQeYg0IglmzoKaS.png", { 1899, 0, 0, 0 }, { 1899, 0, 0, 0 } , {0.224,0.276,0.79,0.69} },
  { "Apple TV+", "apple-tv-plus", "https://image.tmdb.org/t/p/w500/v9SnyvYt0U3KGgBH3Sbh3z4yODe.png", { 350, 0, 0, 0 }, { 350, 0, 0, 0 } , {0.104,0.24,0.89,0.67} },
  { "Paramount+", "paramount-plus", "https://image.tmdb.org/t/p/w500/pkx3klJlwW5JdtaulvDx6hDNtch.png", { 531, 0, 0, 0 }, { 531, 0, 0, 0 } , {0.098,0.25,0.91,0.764} },
  { "Hulu", "hulu", "https://image.tmdb.org/t/p/w500/44uAnmSqvA4yBOdbPWN8YgQHjWm.png", { 15, 0, 0, 0 }, { 15, 0, 0, 0 } , {0.088,0.342,0.936,0.632} },
  { "Peacock", "peacock", "https://image.tmdb.org/t/p/w500/a1UIdq5BrkcAxnxcUhFsNbXnxeu.png", { 386, 387, 0, 0 }, { 386, 387, 0, 0 } , {0.088,0.356,0.936,0.63} },
  { "Crunchyroll", "crunchyroll", "https://image.tmdb.org/t/p/w500/uFL3c4Cq8M6WoLymlC5Y8bmGytV.png", { 283, 0, 0, 0 }, { 283, 0, 0, 0 } , {0.188,0.188,0.814,0.814} },
  { "Starz", "starz", "https://image.tmdb.org/t/p/w500/h25xjouKmiSmFiiqw0aDXbxGZo7.png", { 43, 630, 0, 0 }, { 43, 630, 0, 0 } , {0.088,0.4,0.93,0.602} },
  { "AMC+", "amc-plus", "https://image.tmdb.org/t/p/w500/wsCUflcmL4dCkzBUaGP8cj1cTkh.png", { 526, 0, 0, 0 }, { 526, 0, 0, 0 } , {0.112,0.28,0.964,0.724} },
  { "Crave", "crave", "https://image.tmdb.org/t/p/w500/a2o4bE63LR71m8jHrkx9BnBucN0.png", { 230, 0, 0, 0 }, { 230, 0, 0, 0 } , {0.122,0.412,0.884,0.564} },
  { "Criterion", "criterion", "https://image.tmdb.org/t/p/w500/32XVilXkVbrwV96O3N5i0rtuyd6.png", { 258, 0, 0, 0 }, { 0, 0, 0, 0 } , {0.04,0.028,0.962,0.974} },
  { "Curiosity Stream", "curiosity-stream", "https://image.tmdb.org/t/p/w500/oPrhlrmvdq8QDWVXgHLAZz8B2Of.png", { 190, 603, 0, 0 }, { 190, 603, 0, 0 } , {0.082,0.08,0.924,0.924} },
  { "Discovery+", "discovery-plus", "https://image.tmdb.org/t/p/w500/8B7fVLDHbdZAv7JcZSTqFLVchUq.png", { 520, 524, 584, 0 }, { 520, 524, 584, 0 } , {0.156,0.19,0.846,0.862} },
  { "Hayu", "hayu", "https://image.tmdb.org/t/p/w500/rQt1hWSiUthS3vDuIEO9NiJa3nN.png", { 0, 0, 0, 0 }, { 223, 296, 0, 0 } , {0.1,0.354,0.902,0.648} },
  { "Magellan", "magellan", "https://image.tmdb.org/t/p/w500/hyo2pwkoGKt5Erpz9TfgNQbN8uq.png", { 551, 0, 0, 0 }, { 551, 0, 0, 0 } , {0.078,0.06,0.944,0.944} },
  { "MGM+", "mgm-plus", "https://image.tmdb.org/t/p/w500/q63Uzpu7JAs566vA2G23Lk7LcID.png", { 34, 0, 0, 0 }, { 34, 0, 0, 0 } , {0.05,0.312,0.984,0.714} },
  { "Mubi", "mubi", "https://image.tmdb.org/t/p/w500/k7iSlvgWzZuO4zU5PcBjhABMuia.png", { 11, 0, 0, 0 }, { 0, 0, 0, 0 } , {0.074,0.366,0.928,0.638} },
  { "Pluto TV", "pluto-tv", "https://image.tmdb.org/t/p/w500/fN4czqaMQNLeF6sSSIjGbAWzvwK.png", { 300, 0, 0, 0 }, { 300, 0, 0, 0 } , {0.092,0.194,0.91,0.808} },
  { "Shudder", "shudder", "https://image.tmdb.org/t/p/w500/58O6yqUFM6qoOiBNAddJs7xNKc.png", { 99, 204, 0, 0 }, { 99, 204, 0, 0 } , {0.308,0.248,0.692,0.754} },
  { "Tubi TV", "tubi-tv", "https://image.tmdb.org/t/p/w500/9dEuvA8wg5TSeFBZlPxSVdimJ.png", { 73, 0, 0, 0 }, { 73, 0, 0, 0 } , {0.13,0.38,0.872,0.622} },
};

/* Verified TMDB genre ids. Empty genre = no verified TMDB mapping, so the catalog is omitted. */
static const StreamingCategory CATEGORIES[] = {
  { "New Movies", "movie", "new", "" }, { "New Series", "series", "new", "" },
  { "Popular Movies", "movie", "popular", "" }, { "Popular Series", "series", "popular", "" },
  { "Top Rated Movies", "movie", "top_rated", "" }, { "Top Rated Series", "series", "top_rated", "" },
  { "Action Movies", "movie", "genre", "28" }, { "Action Series", "series", "genre", "10759" },
  { "Adventure Movies", "movie", "genre", "12" }, { "Adventure Series", "series", "genre", "10759" },
  { "Animation Movies", "movie", "genre", "16" }, { "Animation Series", "series", "genre", "16" },
  { "Comedy Movies", "movie", "genre", "35" }, { "Comedy Series", "series", "genre", "35" },
  { "Crime Movies", "movie", "genre", "80" }, { "Crime Series", "series", "genre", "80" },
  { "Documentary Movies", "movie", "genre", "99" }, { "Documentary Series", "series", "genre", "99" },
  { "Drama Movies", "movie", "genre", "18" }, { "Drama Series", "series", "genre", "18" },
  { "Family Movies", "movie", "genre", "10751" }, { "Family Series", "series", "genre", "10751" },
  { "Fantasy Movies", "movie", "genre", "14" }, { "Fantasy Series", "series", "genre", "10765" },
  { "History Movies", "movie", "genre", "36" },
  { "Horror Movies", "movie", "genre", "27" },
  { "Mystery Movies", "movie", "genre", "9648" }, { "Mystery Series", "series", "genre", "9648" },
  { "Reality Series", "series", "genre", "10764" },
  { "Romance Movies", "movie", "genre", "10749" },
  { "Romantic Comedy Movies", "movie", "genre", "10749,35" },
  { "Science Fiction Movies", "movie", "genre", "878" }, { "Science Fiction Series", "series", "genre", "10765" },
  { "Thriller Movies", "movie", "genre", "53" },
  { "War Movies", "movie", "genre", "10752" }, { "War Series", "series", "genre", "10768" },
  { "Western Movies", "movie", "genre", "37" }, { "Western Series", "series", "genre", "37" },
};
#define NCATEGORIES ((int)(sizeof CATEGORIES / sizeof CATEGORIES[0]))

enum { KIND_POPULAR = 0, KIND_NEW, KIND_TOP_RATED, KIND_GENRE };
typedef struct { char region[8]; int ids[4]; int n; } RegionPlan;
typedef struct {
  const Service *svc; char type[8], kind[16], genre[32], cacheKey[240];
  void (*cb)(ItemList *, int, void *); void (*progress)(ItemList *, void *); void *ud; ItemList *list; int cached;
} StreamReq;

static void copy_str(char *dst, size_t cap, const char *s) { size_t n; if (!cap) return; if (!s) { dst[0]=0; return; } n=strlen(s); if(n>=cap)n=cap-1; memcpy(dst,s,n); dst[n]=0; }
static int streq(const char *a,const char *b){return a&&b&&!strcmp(a,b);}
static void urlenc(const char*s,char*o,size_t c){static const char*h="0123456789ABCDEF";size_t n=0;for(;s&&*s&&n+4<c;s++){unsigned char ch=(unsigned char)*s;if((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='_'||ch=='.'||ch=='~')o[n++]=(char)ch;else{o[n++]='%';o[n++]=h[ch>>4];o[n++]=h[ch&15];}}o[n]=0;}
static ItemList *list_empty(int total){ItemList*l=calloc(1,sizeof*l);if(!l)return NULL;l->items=calloc(1,sizeof(Item));l->total=total;return l;}
static ItemList *list_from_metas(const cJSON*m,const char*t,int max,int total){int n=cJSON_GetArraySize(m),k=0;const cJSON*x;ItemList*l=calloc(1,sizeof*l);if(!l)return NULL;if(n>max)n=max;l->items=calloc((size_t)(n?n:1),sizeof(Item));if(!l->items){free(l);return NULL;}l->total=total;cJSON_ArrayForEach(x,m){if(k>=n)break;sb_fill_item(&l->items[k],x,t);if(l->items[k].id[0])k++;}l->n=k;return l;}
static const Service *service_by_slug(const char*slug){for(int i=0;i<SB_STREAMING_SERVICES;i++)if(streq(SERVICES[i].slug,slug))return &SERVICES[i];return NULL;}
static int type_series(const char*t){return streq(t,"series")||streq(t,"tv");}
static int id_listed(const int*ids,int id){for(int i=0;i<4&&ids[i];i++)if(ids[i]==id)return 1;return 0;}
static int service_id_count(const Service*s,int series){int n=0;const int*ids=series?s->tv:s->movie;for(int i=0;i<4&&ids[i];i++)n++;return n;}
static int kind_of(const char*k){if(!k||!*k||streq(k,"popular")||streq(k,"movies")||streq(k,"series"))return KIND_POPULAR;if(streq(k,"new"))return KIND_NEW;if(streq(k,"top_rated"))return KIND_TOP_RATED;if(streq(k,"genre"))return KIND_GENRE;return -1;}

/* ---- public registry -------------------------------------------------------------------------- */
float streaming_card_h(float w){return w*9.0f/16.0f;}
int streaming_service_count(void){return SB_STREAMING_SERVICES;}
const char *streaming_service_name(int i){return i>=0&&i<SB_STREAMING_SERVICES?SERVICES[i].name:"";}
const char *streaming_service_slug(int i){return i>=0&&i<SB_STREAMING_SERVICES?SERVICES[i].slug:"";}
const char *streaming_service_logo(int i){return i>=0&&i<SB_STREAMING_SERVICES?SERVICES[i].logo:"";}
const float *streaming_service_logo_uv(int i){static const float FULL[4]={0,0,1,1};return i>=0&&i<SB_STREAMING_SERVICES?SERVICES[i].uv:FULL;}
int streaming_is(const char*u){return u&&!strncmp(u,SB_STREAMING_PREFIX,strlen(SB_STREAMING_PREFIX));}
int streaming_folder_id(const char*slug,char*out,size_t cap){if(!slug||!out||!cap)return 0;int n=snprintf(out,cap,SB_STREAMING_FOLDER_ID"%s",slug);return n>0&&(size_t)n<cap;}
int streaming_folder_slug(const char*id,char*out,size_t cap){if(!id||!out||!cap)return 0;const char*p=strstr(id,SB_STREAMING_FOLDER_ID);if(!p)return 0;p+=strlen(SB_STREAMING_FOLDER_ID);if(!*p)return 0;copy_str(out,cap,p);return 1;}
int streaming_categories(const char*slug,StreamingCategory*out,int max){
  const Service*s=service_by_slug(slug);int n=0;if(!s||!out||max<=0)return 0;
  for(int i=0;i<NCATEGORIES&&n<max;i++){const StreamingCategory*c=&CATEGORIES[i];int series=type_series(c->type);if(!service_id_count(s,series))continue;if(streq(c->kind,"genre")&&!c->genre[0])continue;out[n++]=*c;}
  return n;
}
int streaming_category_def(const char*slug,const StreamingCategory*cat,CatalogDef*out){
  const Service*s=service_by_slug(slug);if(!s||!cat||!out)return 0;memset(out,0,sizeof*out);
  snprintf(out->title,sizeof out->title,"%s · %s",s->name,cat->name);copy_str(out->type,sizeof out->type,cat->type);snprintf(out->key,sizeof out->key,"sbstream_%s_%s_%s_%s",s->slug,cat->type,cat->kind,cat->genre);snprintf(out->okey,sizeof out->okey,"%s",out->key);
  if(cat->genre[0])snprintf(out->url,sizeof out->url,"%s%s/%s/%s/%s",SB_STREAMING_PREFIX,s->slug,cat->type,cat->kind,cat->genre);
  else snprintf(out->url,sizeof out->url,"%s%s/%s/%s",SB_STREAMING_PREFIX,s->slug,cat->type,cat->kind);return 1;
}

/* ---- HTTP + cache ---------------------------------------------------------------------------- */
static pthread_mutex_t gate_mu=PTHREAD_MUTEX_INITIALIZER,cache_mu=PTHREAD_MUTEX_INITIALIZER;static pthread_cond_t gate_cv=PTHREAD_COND_INITIALIZER;static int gate_active;
static void gate_enter(void){pthread_mutex_lock(&gate_mu);while(gate_active>=SB_STREAMING_MAX_HTTP)pthread_cond_wait(&gate_cv,&gate_mu);gate_active++;pthread_mutex_unlock(&gate_mu);}
static void gate_leave(void){pthread_mutex_lock(&gate_mu);if(gate_active>0)gate_active--;pthread_cond_signal(&gate_cv);pthread_mutex_unlock(&gate_mu);}
static cJSON *tmdb_get_json(const char*path){char url[2048],hdr[480];size_t len=0;int st=0;unsigned char*b;cJSON*j;if(!tmdb_has_key())return NULL;if(!tmdb_call_any(path,url,sizeof url,hdr,sizeof hdr))return NULL;gate_enter();b=net_fetch_sync_hdr(url,hdr[0]?hdr:NULL,&len,&st,12000);gate_leave();if(!b||st<200||st>=300){free(b);return NULL;}j=cJSON_Parse((const char*)b);free(b);return j;}
static cJSON *cache_json(const char*key,long age){size_t len=0;unsigned char*raw;cJSON*j;pthread_mutex_lock(&cache_mu);raw=cache_read(key,age,&len);pthread_mutex_unlock(&cache_mu);if(!raw)return NULL;j=cJSON_Parse((const char*)raw);free(raw);return j;}
static void cache_put(const char*key,const cJSON*j){char*s=cJSON_PrintUnformatted(j);if(!s)return;pthread_mutex_lock(&cache_mu);cache_write(key,(const unsigned char*)s,strlen(s));pthread_mutex_unlock(&cache_mu);cJSON_free(s);}
static cJSON *cached_array(const char*key,long age){cJSON*j=cache_json(key,age);if(!j)return NULL;if(cJSON_IsArray(j))return j;cJSON_Delete(j);return NULL;}
static cJSON *provider_list(int series){const char*key=series?"sbstream:providers:tv":"sbstream:providers:movie";const char*path=series?"/watch/providers/tv":"/watch/providers/movie";int w=series?1:0;static pthread_mutex_t pm=PTHREAD_MUTEX_INITIALIZER;static pthread_cond_t pc=PTHREAD_COND_INITIALIZER;static cJSON*have[2];static int loading[2],done[2];cJSON*disk,*j,*out=NULL,*mem=NULL;const cJSON*results;pthread_mutex_lock(&pm);if(have[w]){mem=cJSON_Duplicate(have[w],1);pthread_mutex_unlock(&pm);return mem;}if(done[w]){pthread_mutex_unlock(&pm);return cached_array(key,SB_STREAMING_PROVIDER_TTL_SEC);}if(loading[w]){while(loading[w])pthread_cond_wait(&pc,&pm);if(have[w])mem=cJSON_Duplicate(have[w],1);pthread_mutex_unlock(&pm);return mem;}loading[w]=1;pthread_mutex_unlock(&pm);disk=cached_array(key,SB_STREAMING_PROVIDER_TTL_SEC);if(disk)out=disk;else{j=tmdb_get_json(path);results=js_arr(j,"results");out=results?cJSON_Duplicate(results,1):NULL;if(j)cJSON_Delete(j);if(out&&cJSON_GetArraySize(out))cache_put(key,out);}pthread_mutex_lock(&pm);if(out){if(have[w])cJSON_Delete(have[w]);have[w]=cJSON_Duplicate(out,1);}done[w]=out!=NULL;loading[w]=0;pthread_cond_broadcast(&pc);pthread_mutex_unlock(&pm);return out;}
static int imdb_for_tmdb(int series,int id,char*out,size_t cap){char key[96],path[96];size_t len=0;unsigned char*raw;cJSON*j;const char*imdb;size_t n;if(!cap)return 0;out[0]=0;snprintf(key,sizeof key,"sbstream:imdb:%s:%d",series?"series":"movie",id);snprintf(path,sizeof path,"/%s/%d/external_ids",series?"tv":"movie",id);pthread_mutex_lock(&cache_mu);raw=cache_read(key,SB_STREAMING_IMDB_TTL_SEC,&len);pthread_mutex_unlock(&cache_mu);if(raw){n=len<cap-1?len:cap-1;memcpy(out,raw,n);out[n]=0;free(raw);return out[0]!=0;}j=tmdb_get_json(path);imdb=j?js_str(j,"imdb_id",""):"";if(!imdb)imdb="";copy_str(out,cap,imdb);if(j){pthread_mutex_lock(&cache_mu);cache_write(key,(const unsigned char*)imdb,strlen(imdb));pthread_mutex_unlock(&cache_mu);cJSON_Delete(j);}return out[0]!=0;}
static int genre_list_cached(int series,cJSON**out){const char*key=series?"sbstream:genres:tv":"sbstream:genres:movie";const char*path=series?"/genre/tv/list?language=en-US":"/genre/movie/list?language=en-US";cJSON*list=cached_array(key,SB_STREAMING_PROVIDER_TTL_SEC);if(!list){cJSON*j=tmdb_get_json(path);const cJSON*src=js_arr(j,"genres");list=src?cJSON_Duplicate(src,1):NULL;if(list&&cJSON_GetArraySize(list))cache_put(key,list);if(j)cJSON_Delete(j);if(!list)return -1;}*out=list;return 1;}
static int genres_exist(int series,const char*ids){cJSON*list=NULL;const char*p;char buf[16];int any=0;if(!ids||!*ids)return 1;if(genre_list_cached(series,&list)<=0)return -1;for(p=ids;;){const char*c=strchr(p,',');size_t n=c?(size_t)(c-p):strlen(p);if(!n||n>=sizeof buf){cJSON_Delete(list);return 0;}memcpy(buf,p,n);buf[n]=0;int id=atoi(buf),found=0;const cJSON*g;cJSON_ArrayForEach(g,list)if((int)js_num(g,"id",0)==id){found=1;break;}if(!found){cJSON_Delete(list);return 0;}any=1;if(!c)break;p=c+1;}cJSON_Delete(list);return any?1:0;}

/* ---- region planning + discovery -------------------------------------------------------------- */
static int plan_region(RegionPlan*p,int n,int max,const char*r,int id){for(int i=0;i<n;i++)if(streq(p[i].region,r)){if(!id_listed(p[i].ids,id)&&p[i].n<4)p[i].ids[p[i].n++]=id;return n;}if(n>=max)return n;copy_str(p[n].region,sizeof p[n].region,r);p[n].ids[0]=id;p[n].n=1;return n+1;}
static int region_plans(const Service*s,int series,RegionPlan*p,int max){int n=0;const int*ids=series?s->tv:s->movie;cJSON*list=provider_list(series),*e;if(!ids[0]){if(list)cJSON_Delete(list);return 0;}if(!list)return -1;cJSON_ArrayForEach(e,list){int pid=(int)js_num(e,"provider_id",0);const cJSON*dp,*r;if(!pid||!id_listed(ids,pid))continue;dp=js_obj(e,"display_priorities");if(!dp)continue;cJSON_ArrayForEach(r,dp){const char*reg=r->string;if(!reg||!*reg||strlen(reg)>4)continue;n=plan_region(p,n,max,reg,pid);} }cJSON_Delete(list);return n;}
static void provider_query(const RegionPlan*p,char*out,size_t cap){size_t n=0;if(!cap)return;out[0]=0;for(int i=0;i<p->n;i++){int k=snprintf(out+n,cap-n,"%s%d",i?"|":"",p->ids[i]);if(k<0||(size_t)k>=cap-n)break;n+=(size_t)k;}}
static void today_iso(char*out){time_t t=time(NULL);struct tm tm;out[0]=0;
#ifdef _WIN32
 if(gmtime_s(&tm,&t))return;
#else
 if(!gmtime_r(&t,&tm))return;
#endif
 strftime(out,11,"%Y-%m-%d",&tm);}
static const char *sort_by(int kind,int series){if(kind==KIND_NEW)return series?"first_air_date.desc":"primary_release_date.desc";if(kind==KIND_TOP_RATED)return "vote_average.desc";return "popularity.desc";}
static cJSON *discover(int series,int kind,const char*genre,const RegionPlan*p){char prov[96],ep[256],reg[32],q[1400],path[1600],today[11]="",et[32]="";const char*sort=sort_by(kind,series);size_t l;int n;provider_query(p,prov,sizeof prov);urlenc(prov,ep,sizeof ep);urlenc(p->region,reg,sizeof reg);n=snprintf(q,sizeof q,"include_adult=false&language=en-US&page=1&sort_by=%s&watch_region=%s&with_watch_providers=%s",sort,reg,ep);if(n<0||(size_t)n>=sizeof q)return NULL;if(kind==KIND_NEW){today_iso(today);urlenc(today,et,sizeof et);l=strlen(q);snprintf(q+l,sizeof q-l,series?"&first_air_date.lte=%s":"&primary_release_date.lte=%s",et);}if(kind==KIND_GENRE&&genre[0]){l=strlen(q);snprintf(q+l,sizeof q-l,"&with_genres=%s",genre);}snprintf(path,sizeof path,"/discover/%s?%s",series?"tv":"movie",q);return tmdb_get_json(path);}

/* ---- merge / sort / metas --------------------------------------------------------------------- */
static int tmdb_id(const cJSON*m){return (int)js_num(m,"id",0);}
static int merged_id(const cJSON*m,int id){const cJSON*x;cJSON_ArrayForEach(x,m)if(tmdb_id(x)==id)return 1;return 0;}
static void merge_results(cJSON*m,const cJSON*r){const cJSON*x;if(!r)return;cJSON_ArrayForEach(x,r){int id=tmdb_id(x);cJSON*c;if(!id||merged_id(m,id))continue;c=cJSON_Duplicate(x,1);if(c)cJSON_AddItemToArray(m,c);}}
static const char *release_key(const cJSON*m,int s){return js_str(m,s?"first_air_date":"release_date","");}
static int cmp_pop(const void*a,const void*b){const cJSON*x=*(cJSON*const*)a,*y=*(cJSON*const*)b;double d=js_num(y,"popularity",0)-js_num(x,"popularity",0);if(d>0)return 1;if(d<0)return -1;return tmdb_id(x)-tmdb_id(y);}
static int cmp_rate(const void*a,const void*b){const cJSON*x=*(cJSON*const*)a,*y=*(cJSON*const*)b;double d=js_num(y,"vote_average",0)-js_num(x,"vote_average",0);if(d>0)return 1;if(d<0)return -1;d=js_num(y,"vote_count",0)-js_num(x,"vote_count",0);if(d>0)return 1;if(d<0)return -1;return tmdb_id(x)-tmdb_id(y);}
static int cmp_new_s(const void*a,const void*b){const cJSON*x=*(cJSON*const*)a,*y=*(cJSON*const*)b;int c=strcmp(release_key(y,1),release_key(x,1));return c?c:tmdb_id(x)-tmdb_id(y);}
static int cmp_new_m(const void*a,const void*b){const cJSON*x=*(cJSON*const*)a,*y=*(cJSON*const*)b;int c=strcmp(release_key(y,0),release_key(x,0));return c?c:tmdb_id(x)-tmdb_id(y);}
static cJSON *sorted_copy(const cJSON*m,int kind,int series){int n=cJSON_GetArraySize(m),i=0;const cJSON*x;cJSON**a,*out;if(!n)return cJSON_CreateArray();a=calloc((size_t)n,sizeof*a);if(!a)return NULL;cJSON_ArrayForEach(x,m)a[i++]=(cJSON*)x;qsort(a,(size_t)n,sizeof*a,kind==KIND_NEW?(series?cmp_new_s:cmp_new_m):kind==KIND_TOP_RATED?cmp_rate:cmp_pop);out=cJSON_CreateArray();if(!out){free(a);return NULL;}for(i=0;i<n;i++){cJSON*c=cJSON_Duplicate(a[i],1);if(c)cJSON_AddItemToArray(out,c);}free(a);return out;}
static void image_url(const char*p,const char*b,char*o,size_t c){if(!p||!*p){o[0]=0;return;}snprintf(o,c,"%s%s",b,p);}
static cJSON *meta_from_tmdb(const cJSON*m,int series,const char*imdb){cJSON*o=cJSON_CreateObject();char poster[512],bg[512];const char*title=js_str(m,series?"name":"title",""),*date=js_str(m,series?"first_air_date":"release_date","");char yr[5]="";if(!o)return NULL;if(date&&strlen(date)>=4){memcpy(yr,date,4);yr[4]=0;}image_url(js_str(m,"poster_path",""),SB_STREAMING_IMG,poster,sizeof poster);image_url(js_str(m,"backdrop_path",""),SB_STREAMING_BG_IMG,bg,sizeof bg);cJSON_AddStringToObject(o,"id",imdb);cJSON_AddStringToObject(o,"type",series?"series":"movie");cJSON_AddStringToObject(o,"name",title);cJSON_AddStringToObject(o,"poster",poster);cJSON_AddStringToObject(o,"background",bg);cJSON_AddStringToObject(o,"logo","");cJSON_AddStringToObject(o,"description",js_str(m,"overview",""));cJSON_AddStringToObject(o,"releaseInfo",yr);cJSON_AddStringToObject(o,"metaLine",yr);if(yr[0])cJSON_AddNumberToObject(o,"year",atoi(yr));return o;}
typedef struct { const cJSON **items; int n, series, next; char (*imdb)[32]; pthread_mutex_t mu; } ImdbPool;
static void *imdb_worker(void*a){ImdbPool*p=a;for(;;){pthread_mutex_lock(&p->mu);int i=p->next++;pthread_mutex_unlock(&p->mu);if(i>=p->n)break;char tmp[32];p->imdb[i][0]=0;if(imdb_for_tmdb(p->series,tmdb_id(p->items[i]),tmp,sizeof tmp))copy_str(p->imdb[i],32,tmp);}return NULL;}
static void resolve_imdb_parallel(cJSON*m,int series,char (*imdb)[32],const cJSON**items,int *outn){
  const cJSON*x;int n=0;cJSON_ArrayForEach(x,m){if(n>=SB_STREAMING_RESOLVE_LIMIT)break;if(!tmdb_id(x))continue;items[n++]=x;}*outn=n;memset(imdb,0,(size_t)(n?n:1)*sizeof *imdb);
  if(!n)return;ImdbPool p;p.items=items;p.n=n;p.series=series;p.next=0;p.imdb=imdb;pthread_mutex_init(&p.mu,NULL);
  pthread_t th[SB_STREAMING_WORKERS];int created=0;for(int i=0;i<SB_STREAMING_WORKERS-1&&created<SB_STREAMING_WORKERS-1;i++)if(pthread_create(&th[created],NULL,imdb_worker,&p)==0)created++;
  imdb_worker(&p);for(int i=0;i<created;i++)pthread_join(th[i],NULL);pthread_mutex_destroy(&p.mu);
}
static void append_imdb_metas(cJSON*m,cJSON*out,int series){
  const cJSON *items[SB_STREAMING_RESOLVE_LIMIT];char (*imdb)[32]=calloc(SB_STREAMING_RESOLVE_LIMIT,sizeof *imdb);int n=0;if(!imdb)return;
  resolve_imdb_parallel(m,series,imdb,items,&n);
  for(int i=0;i<n&&cJSON_GetArraySize(out)<SB_STREAMING_LIMIT;i++){const cJSON*x=items[i],*y;int dup=0;cJSON*meta;if(!imdb[i][0])continue;cJSON_ArrayForEach(y,out)if(streq(js_str(y,"id",""),imdb[i])){dup=1;break;}if(dup)continue;meta=meta_from_tmdb(x,series,imdb[i]);if(meta)cJSON_AddItemToArray(out,meta);}
  free(imdb);
}

static cJSON *final_metas_from_merged(cJSON*merged,int kind,int series){cJSON*sorted=sorted_copy(merged,kind,series),*final=cJSON_CreateArray();if(sorted){append_imdb_metas(sorted,final,series);cJSON_Delete(sorted);}return final;}
static void interim_emit(cJSON*merged,void*ud); /* fwd: defined with the worker below (needs StreamReq) */

/* ---- parallel region discovery (bounded workers + shared HTTP gate; merge in region order) ----- */
typedef struct { RegionPlan*plans;int begin,end,next,series,kind;const char*genre;cJSON**answers;pthread_mutex_t mu; } DiscPool;
static void *disc_worker(void*a){DiscPool*p=a;for(;;){pthread_mutex_lock(&p->mu);int i=p->next++;pthread_mutex_unlock(&p->mu);if(i>=p->end)break;p->answers[i]=discover(p->series,p->kind,p->genre,&p->plans[i]);}return NULL;}
/* Regions run in waves of SB_STREAMING_WORKERS (bounded pool + shared HTTP gate). After the first
   wave, interim() (if any) is called on this worker thread with the merged-so-far array so the
   caller can show first posters without waiting for every region; the final list is unaffected. */
static int disc_fetch_all(RegionPlan*plans,int np,int series,int kind,const char*genre,cJSON*merged,void(*interim)(cJSON*,void*),void*iud){
  if(np<=0)return 0;int answered=0;cJSON**answers=calloc((size_t)np,sizeof*answers);
  if(!answers){for(int i=0;i<np;i++){cJSON*a=discover(series,kind,genre,&plans[i]);if(!a)continue;answered++;merge_results(merged,js_arr(a,"results"));cJSON_Delete(a);if(i==SB_STREAMING_WORKERS-1&&interim&&np>SB_STREAMING_WORKERS)interim(merged,iud);}return answered;}
  for(int begin=0;begin<np;begin+=SB_STREAMING_WORKERS){
    int end=begin+SB_STREAMING_WORKERS<np?begin+SB_STREAMING_WORKERS:np;
    DiscPool pool;pool.plans=plans;pool.begin=begin;pool.end=end;pool.next=begin;pool.series=series;pool.kind=kind;pool.genre=genre;pool.answers=answers;pthread_mutex_init(&pool.mu,NULL);
    pthread_t th[SB_STREAMING_WORKERS];int created=0;for(int t=0;t<SB_STREAMING_WORKERS-1;t++)if(pthread_create(&th[created],NULL,disc_worker,&pool)==0)created++;
    disc_worker(&pool);for(int t=0;t<created;t++)pthread_join(th[t],NULL);pthread_mutex_destroy(&pool.mu);
    for(int i=begin;i<end;i++){if(!answers[i])continue;answered++;merge_results(merged,js_arr(answers[i],"results"));cJSON_Delete(answers[i]);answers[i]=NULL;}
    if(begin==0&&interim&&end<np)interim(merged,iud);
  }
  free(answers);return answered;
}

/* ---- worker ----------------------------------------------------------------------------------- */
/* one in-flight load per cache key: a second caller waits, then serves the cache the first filled */
static pthread_mutex_t fly_mu=PTHREAD_MUTEX_INITIALIZER;static pthread_cond_t fly_cv=PTHREAD_COND_INITIALIZER;static char fly_keys[32][240];static int fly_n;
static int fly_acquire(const char*key){pthread_mutex_lock(&fly_mu);for(;;){int taken=0;for(int i=0;i<fly_n;i++)if(!strcmp(fly_keys[i],key)){taken=1;break;}if(!taken)break;pthread_cond_wait(&fly_cv,&fly_mu);}if(fly_n>=32){pthread_mutex_unlock(&fly_mu);return 0;}copy_str(fly_keys[fly_n++],240,key);pthread_mutex_unlock(&fly_mu);return 1;}
static void fly_release(const char*key){pthread_mutex_lock(&fly_mu);for(int i=0;i<fly_n;i++)if(!strcmp(fly_keys[i],key)){fly_n--;if(i<fly_n)memcpy(fly_keys[i],fly_keys[fly_n],240);break;}pthread_cond_broadcast(&fly_cv);pthread_mutex_unlock(&fly_mu);}
static void interim_emit(cJSON*merged,void*ud){StreamReq*r=ud;if(!r->progress)return;int series=type_series(r->type),kind=kind_of(r->kind);if(kind<0)kind=KIND_POPULAR;cJSON*final=final_metas_from_merged(merged,kind,series);ItemList*l=list_from_metas(final,series?"series":"movie",SB_STREAMING_LIMIT,cJSON_GetArraySize(final));cJSON_Delete(final);if(l){l->total=l->n;r->progress(l,r->ud);}}
static ItemList *streaming_work_inner(StreamReq*r,int*cached,int*total);
static ItemList *streaming_work(StreamReq*r,int*cached,int*total){int reg=fly_acquire(r->cacheKey);ItemList*l=streaming_work_inner(r,cached,total);if(reg)fly_release(r->cacheKey);return l;}
static ItemList *streaming_work_inner(StreamReq*r,int*cached,int*total){int series=type_series(r->type),kind,np,attempted=0,answered=0,mergedCount;RegionPlan*plans;cJSON*merged,*sorted,*final,*hit,*empty;const char*type=series?"series":"movie";*cached=0;*total=0;kind=kind_of(r->kind);if(kind<0)kind=KIND_POPULAR;
 hit=cached_array(r->cacheKey,SB_STREAMING_TTL_SEC);if(hit){ItemList*l=list_from_metas(hit,type,SB_STREAMING_LIMIT,cJSON_GetArraySize(hit));cJSON_Delete(hit);*cached=1;*total=l?l->n:0;return l;}
 if(!service_id_count(r->svc,series)){empty=cJSON_CreateArray();if(empty){cache_put(r->cacheKey,empty);cJSON_Delete(empty);}return list_empty(0);}
 if(!tmdb_has_key())return list_empty(0);
 if(kind==KIND_GENRE){int v=genres_exist(series,r->genre);if(v<=0)return list_empty(v<0?-1:0);}
 plans=calloc(160,sizeof*plans); /* every region TMDB lists for these providers (Netflix alone reports 131) */merged=cJSON_CreateArray();final=cJSON_CreateArray();if(!plans||!merged||!final){free(plans);if(merged)cJSON_Delete(merged);if(final)cJSON_Delete(final);return list_empty(-1);}
 np=region_plans(r->svc,series,plans,160);
 attempted=np>0?np:0;answered=disc_fetch_all(plans,np,series,kind,r->genre,merged,r->progress?interim_emit:NULL,r);
 mergedCount=cJSON_GetArraySize(merged);sorted=sorted_copy(merged,kind,series);if(sorted){append_imdb_metas(sorted,final,series);cJSON_Delete(sorted);}cJSON_Delete(merged);(void)sorted;
 if(answered>0||np==0){if(cJSON_GetArraySize(final)>0||mergedCount==0)cache_put(r->cacheKey,final);}
 {ItemList*l=list_from_metas(final,type,SB_STREAMING_LIMIT,cJSON_GetArraySize(final));int n=l?l->n:0;cJSON_Delete(final);free(plans);if(!l)return list_empty(-1);*total=n;if(!n&&((attempted&&!answered)||np<0))*total=-1;return l;}}
static void on_stream_done(int st,const unsigned char*b,size_t n,void*ud){(void)st;(void)b;(void)n;StreamReq*r=ud;void(*cb)(ItemList*,int,void*)=r->cb;void*user=r->ud;ItemList*l=r->list;int cached=r->cached;free(r);if(cb)cb(l?l:list_empty(0),cached,user);else if(l)itemlist_free(l);}
static void *stream_thread(void*arg){StreamReq*r=arg;int cached=0,total=0;r->list=streaming_work(r,&cached,&total);r->cached=cached;if(r->list)r->list->total=total;net_file("",on_stream_done,r);return NULL;}
void streaming_catalog(const CatalogDef*d,void(*cb)(ItemList*,int,void*),void*ud){streaming_catalog_ex(d,cb,NULL,ud);}
void streaming_catalog_ex(const CatalogDef*d,void(*cb)(ItemList*,int,void*),void(*progress)(ItemList*,void*),void*ud){StreamReq*r;pthread_t t;char slug[32]="",type[16]="movie",kind[32]="popular",genre[32]="";const Service*s;int k;if(!d||!streaming_is(d->url)){if(cb){ItemList*l=list_empty(0);if(l)cb(l,0,ud);}return;}
 {const char*p=d->url+strlen(SB_STREAMING_PREFIX);int f=sscanf(p,"%31[^/]/%15[^/]/%31[^/]/%31[^/]",slug,type,kind,genre);if(f<2){if(cb){ItemList*l=list_empty(0);if(l)cb(l,0,ud);}return;}if(f<3||!kind[0])copy_str(kind,sizeof kind,"popular");if(streq(type,"movies"))copy_str(type,sizeof type,"movie");if(streq(type,"tv"))copy_str(type,sizeof type,"series");}
 s=service_by_slug(slug);if(!s){if(cb){ItemList*l=list_empty(0);if(l)cb(l,0,ud);}return;}k=kind_of(kind);if(k<0)k=KIND_POPULAR;r=calloc(1,sizeof*r);if(!r){if(cb){ItemList*l=list_empty(0);if(l)cb(l,0,ud);}return;}r->svc=s;copy_str(r->type,sizeof r->type,type_series(type)?"series":"movie");copy_str(r->kind,sizeof r->kind,kind);copy_str(r->genre,sizeof r->genre,genre);r->cb=cb;r->progress=progress;r->ud=ud;snprintf(r->cacheKey,sizeof r->cacheKey,"sbstream:%s:%s:%s:%s:%s",SB_STREAMING_CACHE_VERSION,s->slug,r->type,r->kind,r->genre);r->cacheKey[sizeof r->cacheKey-1]=0;
 if(pthread_create(&t,NULL,stream_thread,r)==0){pthread_detach(t);return;}{int cached=0,total=0;ItemList*l=streaming_work(r,&cached,&total);if(l)l->total=total;if(cb)cb(l?l:list_empty(0),cached,ud);else if(l)itemlist_free(l);free(r);}}
