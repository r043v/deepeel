// satref: the Saturnus 2.2.1 (sat221) reference as a live producer for `deepeel desync watch`,
// and a refpipe producer: under `deepeel desync ingest` it sends its memory areas under the domain names
// of the m0boy Saturn machine (big-endian bytes), and the shared writer makes the DSY3.
//
// SAT1 carries the controller type, language and initial RTC. Each track in
// the supported CUE layout has its own raw 2352-byte sector file.
#define main waterbox_main
#include "bizhawk.cpp"
#undef main
extern "C" void* alloc_invisible(size_t s){return calloc(1,s);}
extern "C" void* alloc_sealed(size_t s){return calloc(1,s);}
extern "C" void* alloc_plain(size_t s){return calloc(1,s);}
extern "C" void _debug_puts(const char*s){fprintf(stderr,"%s\n",s);}
#include "../../src/explore/md_ref_feed.h"
#include "../../src/core/refpipe.h"
#include <unistd.h>
#include <string>
#include <vector>

FILE *bios,*tracks[64]; int starts[64]; FrontendTOC toc;
static int g_ref_frame; int xa_frame;
extern "C" int ref_current_frame(void){return g_ref_frame;}

static std::string dirname_of(const std::string &p){ size_t s=p.find_last_of('/'); return s==std::string::npos?std::string("."):p.substr(0,s); }

namespace MDFN_IEN_SS { namespace VDP2 { const uint16 *ref_vdp2_rawregs(void); } }
int main(){
    const char *feedp=getenv("DEEPEEL_REF_FEED"), *maskp=getenv("DEEPEEL_SAT_MASKS");
    const char *rom=getenv("DEEPEEL_SAT_ROM"), *biosp=getenv("BIZHAWK_SAT_BIOS");
    if(!feedp||!maskp||!rom||!biosp){fprintf(stderr,"satref: needs DEEPEEL_REF_FEED, DEEPEEL_SAT_MASKS, DEEPEEL_SAT_ROM and BIZHAWK_SAT_BIOS\n");return 2;}
    DpMdRefFeed *feed=dp_md_ref_feed_open(feedp,0);
    if(!feed||feed->magic!=DP_MDRF_MAGIC){fprintf(stderr,"satref: bad feed %s\n",feedp);return 3;}
    // ---- movie masks (the watch writer's SAT1 layout)
    FILE *mf=fopen(maskp,"rb"); if(!mf){perror(maskp);return 4;}
    std::vector<unsigned char> mk; { unsigned char b[65536]; size_t n; while((n=fread(b,1,sizeof b,mf))>0) mk.insert(mk.end(),b,b+n); } fclose(mf);
    int mode=0,lang=5,dat=0,width=2; unsigned rtc=1262304000;
    if(mk.size()>=12 && mk[0]=='S'&&mk[1]=='A'&&mk[2]=='T'&&mk[3]=='1'){
        mode=mk[4]; lang=mk[5]; dat=12; width=mode?6:2;
        if(mk[6]&1) rtc=(unsigned)mk[8]|((unsigned)mk[9]<<8)|((unsigned)mk[10]<<16)|((unsigned)mk[11]<<24);
    }
    long total=(long)((mk.size()-(size_t)dat)/(size_t)width);
    if(getenv("DEEPEEL_SAT_FRAMES")){ long t=atol(getenv("DEEPEEL_SAT_FRAMES")); if(t>0&&t<total) total=t; }
    const bool live_pad=getenv("SATREF_LIVE")!=NULL;   // a played watch: the candidate appends its pad records to the masks file, frame by frame
    if(live_pad){ total=getenv("DEEPEEL_SAT_FRAMES")?atol(getenv("DEEPEEL_SAT_FRAMES")):(1L<<30); }
    // ---- cue: tracks, their file sizes and the cue's own INDEX 01 offsets
    std::string cue(rom), dir=dirname_of(cue);
    FILE *cf=fopen(cue.c_str(),"r"); if(!cf){perror(cue.c_str());return 5;}
    std::string curfile; int ntracks=0; int idx01[64]={0}, control[64]={}; std::string paths[64];
    char line[1024];
    while(fgets(line,sizeof line,cf)){
        if(!strncmp(line,"FILE \"",6)){ char *q=strchr(line+6,'\"'); if(q){ curfile.assign(line+6,(size_t)(q-(line+6))); } }
        else if(!strncmp(line,"  TRACK ",8)||!strncmp(line,"TRACK ",6)){ if(ntracks<63){ ntracks++; control[ntracks]=strstr(line,"AUDIO")?0:4; paths[ntracks]=dir+"/"+curfile; } }
        else { const char *ix=strstr(line,"INDEX 01 "); if(ix&&ntracks>0){ int m=0,s=0,fr=0; if(sscanf(ix+9,"%d:%d:%d",&m,&s,&fr)==3) idx01[ntracks]=m*4500+s*75+fr; } }
    }
    fclose(cf);
    toc.FirstTrack=1; toc.LastTrack=ntracks;
    for(int i=1;i<=ntracks;i++){
        tracks[i]=fopen(paths[i].c_str(),"rb");
        if(!tracks[i]){perror(paths[i].c_str());return 6;}
        fseek(tracks[i],0,2); starts[i+1]=starts[i]+(int)(ftell(tracks[i])/2352);
        toc.Tracks[i]={1,control[i],starts[i]+idx01[i],1};
    }
    toc.Tracks[100]={1,0,starts[ntracks+1],1};
    bios=fopen(biosp,"rb"); if(!bios){perror(biosp);return 7;}
    SetFirmwareCallbacks([](const char*){return 524288;},[](const char*,uint8_t*p){rewind(bios);fread(p,1,524288,bios);});
    SetCDCallbacks([](int,FrontendTOC*t){*t=toc;},[](int,int l,uint8_t*p){memset(p,0,2448);int i=toc.LastTrack;while(i>1&&l<starts[i])i--; if(l>=0){fseek(tracks[i],(l-starts[i])*2352L,0);fread(p,1,2352,tracks[i]);
        auto bcd=[](int x){return x/10*16+x%10;}; int t=l-toc.Tracks[i].Lba;
        uint8_t q[12]={};q[0]=(toc.Tracks[i].Control<<4)|1;q[1]=bcd(i);q[2]=t>=0;
        auto msf=[&](int a,int n){q[a]=bcd(n/4500);q[a+1]=bcd(n/75%60);q[a+2]=bcd(n%75);};
        msf(3,abs(t));msf(7,l+150);unsigned crc=0;
        for(int k=0;k<10;k++){crc^=q[k]<<8;for(int u=0;u<8;u++)crc=crc&32768?(crc<<1)^0x1021:crc<<1;}
        q[10]=~crc>>8;q[11]=~crc;for(int k=0;k<96;k++)p[2352+k]=((q[k/8]>>(7-k%8))&1)<<6;}});
    if(!Init(1,-1,1,1))return 2;
    int dev[12]={mode?2:1,1},mt[2]={};SetupInput(dev,mt);SetRtc((int64_t)rtc,lang);SetDisk(0,false);SetInputCallback([](){});
    MemoryArea areas[64]={};GetMemoryAreas(areas);
    // the machine's domain names; `cap` = the size m0boy declares (Saturnus sizes Sound Ram for the ST-V)
    static const struct { const char *area,*name; uint32_t cap; } want[]={{"Work Ram High","wram",0x100000},{"Work Ram Low","lram",0x100000},
        {"VDP2 Ram","vram",0x80000},{"VDP2 CRam","cram",0x1000},{"VDP1 Ram","vdp1",0x80000},{"Sound Ram","sound",0x80000}};
    const char *dn[8]; const uint8_t *src[8]; uint32_t dl[8]; std::vector<uint8_t> be[8]; const uint8_t *dp[8]; unsigned nd=0;
    for(auto&d:want) for(auto&a:areas) if(a.Name&&!strcmp(a.Name,d.area)){
        dn[nd]=d.name; src[nd]=(const uint8_t*)a.Data; dl[nd]=(uint64_t)a.Size<d.cap?(uint32_t)a.Size:d.cap;
        be[nd].resize(dl[nd]); dp[nd]=be[nd].data(); nd++; break; }
    if(!nd||strcmp(dn[0],"wram"))return 3;
    // register files the core keeps outside its memory areas: the captured domain "vdp2reg" (512 bytes, big-endian words, as m0boy's)
    const unsigned vdp2reg_i=nd; dn[nd]="vdp2reg"; src[nd]=NULL; dl[nd]=512; be[nd].resize(512); dp[nd]=be[nd].data(); nd++;
    static uint32_t v[1024*1024];static int16_t aud[32768];MyFrameInfo f={};f.VideoBuffer=v;f.SoundBuffer=aud;
    DpRefOut *out=dp_refout_open();   // NULL outside `desync ingest`: the tile feed alone
    uint8_t pad[384]={};
    // masks bit layouts: mode 1 = kernel DpSaturnPad (Up,Down,Left,Right,X,Y,Z,Start,A,B,C);
    // mode 0 = the digital libretro-like pack written by dp_bizhawk_write_saturn_masks.
    static const int src_to_old[11]={0,1,2,3,6,4,5,7,10,9,8};
    // SaturnusControllerDeck.Gamepad packs digital buttons in bus order.
    auto digital=[](uint8_t *dst, const unsigned char *record){
        static const int bits[]={10,2,-1,11,4,5,6,7,8,1,0,9,15,3};
        unsigned pk=record[0]|(record[1]<<8), value=0;
        for(int i=0;i<14;i++) if(bits[i]>=0 && (pk&(1u<<i))) value|=1u<<bits[i];
        dst[0]=value; dst[1]=value>>8;
    };
    std::vector<unsigned char> second;
    if(!mode && !live_pad){
        FILE *p2=fopen((std::string(maskp)+".p2").c_str(),"rb");
        if(p2){
            second.resize(2*total);
            size_t got=fread(second.data(),1,second.size(),p2);
            fclose(p2);
            if(got!=second.size()){fprintf(stderr,"satref: truncated P2 masks\n");return 4;}
        }
    }
    for(long n=1;n<=total;n++){
        while(!getenv("SATREF_FREE") && !feed->done && (int32_t)feed->leader + 2 < (int32_t)n) usleep(1000);   // the candidate/UI leads (SATREF_FREE: standalone run)
        long mi = getenv("SATREF_MASK_LAG") ? n - atol(getenv("SATREF_MASK_LAG")) : n - 1;
        if (mi > total - 1) mi = total - 1; if (mi < 0) mi = 0;
        if(live_pad){   // wait until the candidate has played this frame
            size_t need=(size_t)dat+(size_t)(mi+1)*(size_t)width;
            while(mk.size()<need){
                FILE *lf=fopen(maskp,"rb");
                if(lf){ fseek(lf,(long)mk.size(),SEEK_SET); unsigned char b[4096]; size_t k; while((k=fread(b,1,sizeof b,lf))>0) mk.insert(mk.end(),b,b+k); fclose(lf); }
                if(mk.size()>=need) break;
                if(feed->done) return 0;
                usleep(2000);
            }
        }
        size_t off=(size_t)dat+(size_t)mi*(size_t)width;
        unsigned b=0; int x=128,y=128,l=0,r=0;
        if(mode==1){
            unsigned mb=(unsigned)mk[off]|((unsigned)mk[off+1]<<8);
            for(int i=0;i<11;i++) if(mb&(1u<<i)) b|=1u<<src_to_old[i];
            x=mk[off+2]; y=mk[off+3]; l=mk[off+4]; r=mk[off+5];
            pad[0]=b;pad[1]=(b>>8)|16;pad[2]=x;pad[3]=y;pad[4]=l;pad[5]=r;
        } else {
            digital(pad,&mk[off]);
            if(!second.empty()) digital(pad+32,&second[2*mi]);
        }
        g_ref_frame=(int)n; xa_frame=(int)n; SetControllerData(pad); FrameAdvance(f);
        // ---- reference tile feed (BGRA, halved when the Saturn is in a hi-res mode)
        int fw=f.Width,fh=f.Height;
        if(fw>0&&fh>0){
            int sx=fw>DP_MDRF_MAX_W?2:1, sy=fh>DP_MDRF_MAX_H?2:1;
            int ow=fw/sx, oh=fh/sy;
            static uint32_t out[DP_MDRF_MAX_W*DP_MDRF_MAX_H];
            for(int yy=0;yy<oh;yy++) for(int xx=0;xx<ow;xx++){ uint32_t c=v[(size_t)yy*sy*fw+(size_t)xx*sx]; out[(size_t)yy*ow+xx]=0xFF000000u|(c&0xFFFFFFu); }
            dp_md_ref_publish(feed,out,ow,oh,(uint32_t)n,(uint32_t)total,n==total);
        }
        { const char *pd=getenv("SATREF_PPM_DIR");
          static long pstep = -1; if(pstep<0) pstep = getenv("SATREF_PPM_STEP") ? atol(getenv("SATREF_PPM_STEP")) : 25;
          static long pfrom = -1, pto; if(pfrom<0){ pfrom = getenv("SATREF_PPM_FROM") ? atol(getenv("SATREF_PPM_FROM")) : 900; pto = getenv("SATREF_PPM_TO") ? atol(getenv("SATREF_PPM_TO")) : 1700; }
          if(pd && n>=pfrom && n<=pto && n%pstep==0){
            char pp[512]; snprintf(pp,sizeof pp,"%s/f%05ld.ppm",pd,n);
            FILE*pf=fopen(pp,"wb"); if(pf){fprintf(pf,"P6\n%d %d\n255\n",fw,fh);
              for(int yy=0;yy<fh;yy++)for(int xx=0;xx<fw;xx++){uint32_t c=v[(size_t)yy*fw+xx];fputc((c>>16)&255,pf);fputc((c>>8)&255,pf);fputc(c&255,pf);} fclose(pf);} } }
        // SATREF_RAMDIR + SATREF_RAMFROM/_TO/_STEP: raw big-endian dumps of every domain (wram, lram, vdp1, ...)
        { const char *rd=getenv("SATREF_RAMDIR"); static long rf=-1,rt,rs;
          if(rf<0){ rf=getenv("SATREF_RAMFROM")?atol(getenv("SATREF_RAMFROM")):0; rt=getenv("SATREF_RAMTO")?atol(getenv("SATREF_RAMTO")):0; rs=getenv("SATREF_RAMSTEP")?atol(getenv("SATREF_RAMSTEP")):100; }
          if(rd && n>=rf && n<=rt && n%rs==0) for(unsigned i=0;i<nd;i++) if(src[i]){ char pp[512]; snprintf(pp,sizeof pp,"%s/%s%05ld.bin",rd,dn[i],n);
              FILE*pf=fopen(pp,"wb"); if(pf){ for(uint32_t j=0;j<dl[i];j++) fputc(src[i][j^1],pf); fclose(pf);} } }
        // ---- the capture: host-order words back to the Saturn's byte order
        if(out){
            for(unsigned i=0;i<nd;i++) if(i!=vdp2reg_i) for(uint32_t j=0;j<dl[i];j++) be[i][j]=src[i][j^1];
            { const uint16_t *rr=MDFN_IEN_SS::VDP2::ref_vdp2_rawregs(); for(unsigned k=0;k<256;k++){ be[vdp2reg_i][2*k]=rr[k]>>8; be[vdp2reg_i][2*k+1]=rr[k]&255; } }
            if(!dp_refout_frame(out,(uint32_t)n,nd,dn,dp,dl,NULL,0,0)) return 8;
        }
    }
    dp_refout_close(out);
    if(!feed->done) feed->done=1;
    return 0;
}
