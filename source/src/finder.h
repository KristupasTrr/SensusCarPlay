#pragma once
// Bonjour. Tells the phone of our receiver, looks for the phone's CarPlay service and asks
// it over HTTP to connect to us, as the factory receiver does. On a thread of its own.
namespace finder {
using Ref=void*;
static struct {
    int (*announce)(Ref*,DWORD,DWORD,const char*,const char*,const char*,const char*,unsigned short,unsigned short,const void*,void*,void*);
    int (*browse)(Ref*,DWORD,DWORD,const char*,const char*,void*,void*);
    int (*resolve)(Ref*,DWORD,DWORD,const char*,const char*,const char*,void*,void*);
    int (*address)(Ref*,DWORD,DWORD,DWORD,const char*,void*,void*);
    int (*socket)(Ref);
    int (*process)(Ref);
    void (*close)(Ref);
} api;
enum : unsigned { FirstPort=52280, Ports=16 };            // by which we go out to the phone
static check::Status *status;
static volatile unsigned stop,joined;
static unsigned door;                                     // of our receiver
enum { Refs=6 };
static Ref ref[Refs];                                     // announced, looking, the phone's port, its address, looking for receivers, one of them
static char name[300],kind[100],domain[300],host[300];
static DWORD card;
enum Stage { Absent, Resolve, WaitingPort, Lookup, WaitingAddress, Ready };
static Stage stage;
static unsigned farPort,started,retryDelay;
static bool browseFailed;
// All timers below use elapsed milliseconds so a tick counter wrap is harmless.
struct Caller {
    unsigned last,delay,failures,since;
    bool accepted;
    bool due(unsigned now) const { return now-last>=delay; }
    void result(unsigned now,bool yes) {
        last=now;
        if(yes) {
            if(!accepted) { accepted=true; since=now; }
            failures=0; delay=8000;
        } else {
            if(failures<5) ++failures;
            delay=failures<3 ? 1500 : failures<5 ? 5000 : 15000;
        }
    }
};
static Caller caller;
static sock::Address phone;
static bool equal(const char *a,const char *b) { return b && strlen(a)==strlen(b) && !memcmp(a,b,strlen(a)); }
static void reset(Stage next) {
    stage=next;
    phone=sock::Address{};
    caller=Caller{};
    retryDelay=0;
    status->asked=0;
    status->phone=next==Absent ? 0 : 1;
}
static void retryLookup() {
    reset(Resolve);
    started=GetTickCount(); retryDelay=1000;
}
static void copy(char *to,const char *s,unsigned room) { unsigned i=0; for(;s && s[i] && i+1<room;i++) to[i]=s[i]; to[i]=0; }
static void drop(int i) { if(ref[i]) api.close(ref[i]); ref[i]=0; }
static void onAnnounce(Ref,DWORD,int e,const char*,const char*,const char*,void*) { status->shown=e ? 0x10000u|(unsigned)(e&0xffff) : 1; ihu_log(L"[bonjour] our receiver: %d",e); }
static void onFound(Ref,DWORD flags,DWORD at,int e,const char *n,const char *k,const char *d,void*) {
    if(e) { ihu_log(L"[bonjour] looking for the phone: %d",e); browseFailed=true; reset(Absent); return; }
    ihu_log(L"[bonjour] the phone %s, card %u",flags&2?L"appears":L"goes",(unsigned)at);
    const bool current=stage!=Absent && at==card && equal(name,n) && equal(kind,k) && equal(domain,d);
    if(!(flags&2)) { if(current) reset(Absent); return; }
    if(current) return;
    copy(name,n,sizeof name); copy(kind,k,sizeof kind); copy(domain,d,sizeof domain);
    card=at; reset(Resolve);
}
static void onPort(Ref,DWORD,DWORD at,int e,const char*,const char *h,unsigned short port,unsigned short,const unsigned char*,void*) {
    if(stage<WaitingPort) return;
    if(e) { ihu_log(L"[bonjour] the phone's port: %d",e); retryLookup(); return; }
    if(at!=card || !h || !port) return;
    const unsigned next=(unsigned)(port&255)<<8|port>>8;
    if(stage>WaitingPort && next==farPort && equal(host,h)) return;
    copy(host,h,sizeof host);
    farPort=next;
    reset(Lookup);
}
static bool local(const unsigned char *a) { return a[8]==0xfe && (a[9]&0xc0)==0x80; }
static void onAddress(Ref,DWORD flags,DWORD at,int e,const char*,const unsigned char *a,DWORD,void*) {
    if(stage<WaitingAddress) return;
    if(e) { ihu_log(L"[bonjour] the phone's address: %d",e); retryLookup(); return; }
    if(at!=card || !a || a[0]!=23) return;
    const bool current=stage==Ready && !memcmp(phone.b+8,a+8,16);
    if(!(flags&2)) {
        if(current) { ihu_log(L"[bonjour] phone address removed"); reset(WaitingAddress); started=GetTickCount(); }
        return;
    }
    if(current || (stage==Ready && local(phone.b) && !local(a))) return;
    reset(Ready);
    phone=sock::any();
    memcpy(phone.b+8,a+8,16);
    sock::setPort(phone,farPort);
    // Bonjour adds ten millions to the number of a card that has IPv6 only.
    const unsigned scope=card>=10000000u ? card-10000000u : card;
    if(local(phone.b)) memcpy(phone.b+24,&scope,4);
    status->phone=2;
    ihu_log(L"[bonjour] phone address ready");
}
// The receivers the phone can see: ours, and the car's own, which has another number.
static char receivers[4][300];
static unsigned found,asked_,cardOf[4];
static volatile unsigned known;                           // the number of the car's own
static u8 factory[6];
static void onReceiver(Ref,DWORD flags,DWORD at,int e,const char *n,const char*,const char*,void*) {
    if(e) { ihu_log(L"[bonjour] looking for receivers: %d",e); return; }
    ihu_log(L"[bonjour] a receiver %s, card %u",flags&2?L"appears":L"goes",(unsigned)at);
    if((flags&2) && found<4) { copy(receivers[found],n,sizeof receivers[0]); cardOf[found++]=at; }
}
static void onRecord(Ref,DWORD,DWORD at,int e,const char*,const char*,unsigned short port,unsigned short size,const unsigned char *t,void*) {
    if(e) { ihu_log(L"[bonjour] a receiver's record: %d",e); return; }
    static const char *const open[]={"features","flags","model","srcvers","protovers","vv","rhd"};
    static wchar_t line[400];
    unsigned o=0; bool mine=false;
    for(unsigned i=0;i<size && t && i+1+t[i]<=size;i+=1u+t[i]) {
        const char *s=(const char*)t+i+1; const unsigned n=t[i];
        unsigned k=0;
        while(k<n && s[k]!='=') k++;
        bool show=false;
        for(const char *w:open) if(strlen(w)==k && !memcmp(w,s,k)) show=true;
        for(unsigned c=0;c<(show?n:k) && o<390;c++) line[o++]=(wchar_t)(unsigned char)s[c];
        if(o<390) line[o++]=L' ';
        if(k==8 && !memcmp(s,"deviceid",8) && n==26) {
            mine=!memcmp(s+9,session::macText,17);
            if(!mine) {
                for(unsigned b=0;b<6;b++) { unsigned v=0; for(unsigned h=0;h<2;h++) { const char c=s[9+3*b+h]; v=v<<4|(unsigned)(c<='9' ? c-'0' : (c|32)-'a'+10); } factory[b]=(u8)v; }
                known=1;
            }
        }
    }
    line[o]=0;
    ihu_log(L"[bonjour] %s receiver, card %u, port %u: %s",mine?L"our":L"the other",(unsigned)at,(unsigned)((port&255)<<8|port>>8),line);
}
static bool load() {
    HANDLE d=LoadLibraryW(L"dnssd.dll");
    const struct { void **to; const wchar_t *name; } want[]={
        {(void**)&api.announce,L"DNSServiceRegister"},{(void**)&api.browse,L"DNSServiceBrowse"},{(void**)&api.resolve,L"DNSServiceResolve"},
        {(void**)&api.address,L"DNSServiceGetAddrInfo"},{(void**)&api.socket,L"DNSServiceRefSockFD"},{(void**)&api.process,L"DNSServiceProcessResult"},
        {(void**)&api.close,L"DNSServiceRefDeallocate"}};
    for(auto &f:want) if(!d || !(*f.to=GetProcAddressW(d,f.name))) { ihu_log(L"[bonjour] dnssd.dll has no %s",f.name); return false; }
    return true;
}
static unsigned record(unsigned char *to) {
    char pk[65],line[120];
    unsigned at=0;
    pairing::hex(pk,pairing::me.pk,32);
    auto add=[&](const char *key,const char *value) {
        unsigned n=0;
        while(*key) line[n++]=*key++;
        while(*value) line[n++]=*value++;
        to[at++]=(unsigned char)n; memcpy(to+at,line,n); at+=n;
    };
    add("deviceid=",session::macText); add("features=","0x44540380,0x61"); add("flags=","0x4"); add("model=",session::Name);
    add("srcvers=",session::Version); add("protovers=","1.1"); add("pi=",pairing::me.id); add("pk=",pk);
    return at;
}
// "Connect to the receiver with this number." Its answer is a line of HTTP.
static bool ask(const u8 *mac) {
    static unsigned turn;
    static char text[512];
    unsigned at=0;
    auto add=[&](const char *s) { while(*s) text[at++]=*s++; };
    unsigned long long v=0;
    for(unsigned i=0;i<6;i++) v=v<<8|mac[i];
    char d[20]; unsigned k=0;
    do { unsigned rest=0; unsigned long long q=0; for(int i=47;i>=0;i--) { rest=rest<<1|((unsigned)(v>>i)&1); if(rest>=10) { rest-=10; q|=1ull<<i; } } d[k++]=(char)('0'+rest); v=q; } while(v);
    add("GET /ctrl-int/1/connect HTTP/1.1\r\nHost: "); 
    for(const char *h=host;*h && at<300;) text[at++]=*h++;
    add("\r\nUser-Agent: AirPlay/"); add(session::Version); add("\r\nAirPlay-Receiver-Device-ID: ");
    while(k) text[at++]=d[--k];
    add("\r\nConnection: close\r\n\r\n");
    const sock::S s=sock::connect(phone,FirstPort+turn++%Ports,3000);
    if(s==sock::None) { status->asked=2; ihu_log(L"[bonjour] could not reach the phone"); return false; }
    unsigned code=0;
    if(sock::putAll(s,text,at)) {
        const unsigned start=GetTickCount();
        unsigned got=0;
        while(got<12 && !stop) {
            unsigned char ready=0;
            const unsigned elapsed=GetTickCount()-start;
            if(elapsed>=3000 || sock::wait(&s,1,&ready,3000-elapsed)<=0) break;
            const int n=sock::receive(s,text+got,sizeof text-got);
            if(n<=0) break;
            got+=(unsigned)n;
        }
        if(got>=12 && !memcmp(text,"HTTP/1.",7) && text[8]==' ' && text[9]>='1' && text[9]<='5' &&
           text[10]>='0' && text[10]<='9' && text[11]>='0' && text[11]<='9')
            code=(unsigned)(text[9]-'0')*100+(unsigned)(text[10]-'0')*10+(unsigned)(text[11]-'0');
    }
    sock::close(s);
    const bool good=code>=200 && code<300;
    status->asked=code ? code : 1;
    ihu_log(L"[bonjour] asked the phone to connect: %u",code);
    return good;
}
static void announce() {
    static unsigned char txt[600];
    const unsigned n=record(txt);
    const int e=api.announce(&ref[0],0,0,session::Name,"_airplay._tcp",0,0,(unsigned short)(door>>8|(door&255)<<8),(unsigned short)n,txt,(void*)onAnnounce,0);
    if(e) { ref[0]=0; onAnnounce(0,0,e,0,0,0,0); }
}
// The phone says yes and does not come? Then: 1. is asked to go to the car's own receiver, whose
// door is shut: it shows whether the phone tries at all. 2. we answer to the number of that receiver.
enum : unsigned { Second=40000, Third=65000 };
// Only close references after DNSServiceProcessResult has returned. A browse event
// may invalidate both lookups in the very same select batch.
static void process(int i) {
    const int e=api.process(ref[i]);
    if(!e) return;
    ihu_log(L"[bonjour] line %d ends: %d",i,e);
    drop(i);
    if(i==1) reset(Absent);
    if((i==2 && stage>=WaitingPort) || (i==3 && stage>=WaitingAddress)) retryLookup();
}
static void discover() {
    static unsigned stopped;
    if(browseFailed) { drop(1); browseFailed=false; }
    const unsigned now=GetTickCount();
    if((stage==WaitingPort || stage==WaitingAddress) && now-started>=5000) {
        ihu_log(L"[bonjour] lookup timed out at stage %u, retrying",(unsigned)stage);
        reset(Resolve);
    }
    if(stage<=Resolve) {
        drop(2); drop(3);
        if(stage==Absent || now-started<retryDelay) return;
        stage=WaitingPort; started=now;
        const int e=api.resolve(&ref[2],0,card,name,kind,domain,(void*)onPort,0);
        if(e) { ref[2]=0; ihu_log(L"[bonjour] port: %d",e); retryLookup(); }
    } else if(stage==Lookup) {
        drop(3); stage=WaitingAddress; started=now;
        // The factory receiver may not call the phone to itself while we are at it.
        if(stopped!=farPort && wall::lets) { stopped=farPort; wall::rule(wall::Out6,6,false,farPort,1,false); }
        const int e=api.address(&ref[3],0,card,2,host,(void*)onAddress,0);
        if(e) { ref[3]=0; ihu_log(L"[bonjour] address: %d",e); retryLookup(); }
    }
}
static DWORD run(void*) {
    if(!load()) { status->problem=4; return 0; }
    int e;
    // Bonjour may start late or restart while the receiver is listening.
    unsigned began=GetTickCount()-5000;
    auto begin=[&] {
        if((ref[0] && ref[1] && ref[4]) || GetTickCount()-began<5000) return;
        began=GetTickCount();
        if(!ref[0]) announce();
        if(!ref[4] && (e=api.browse(&ref[4],0,0,"_airplay._tcp",0,(void*)onReceiver,0))) { ref[4]=0; ihu_log(L"[bonjour] looking for receivers: %d",e); }
        if(!ref[1]) {
            if((e=api.browse(&ref[1],0,0,"_carplay-ctrl._tcp",0,(void*)onFound,0))) { ref[1]=0; ihu_log(L"[bonjour] looking: %d",e); status->problem=4; }
            else if(status->problem==4) status->problem=0;
        }
    };
    begin();
    unsigned part=0,looked=0;
    u8 original[6]; memcpy(original,pairing::me.mac,6);
    while(!stop) {
        begin();
        sock::S list[Refs]; unsigned char ready[Refs];
        for(int i=0;i<Refs;i++) list[i]=ref[i] ? (sock::S)api.socket(ref[i]) : sock::None;
        if(sock::wait(list,Refs,ready,100)>0) for(int i=0;i<Refs;i++) if(ready[i] && ref[i]) process(i);
        discover();
        if(part && !caller.accepted && !joined) {
            if(part==2) {
                drop(0); memcpy(pairing::me.mac,original,6); session::makeMac(); announce();
            }
            part=0;
        }
        // Each receiver for two seconds
        if((ref[5] || asked_<found) && GetTickCount()-looked>2000) {
            drop(5); looked=GetTickCount();
            if(asked_<found) { if((e=api.resolve(&ref[5],0,cardOf[asked_],receivers[asked_],"_airplay._tcp","local.",(void*)onRecord,0))) { ref[5]=0; ihu_log(L"[bonjour] record: %d",e); } ++asked_; }
        }
        if(caller.accepted && !joined && known) {
            const unsigned t=GetTickCount()-caller.since;
            if(part==0 && t>Second) { part=1; caller.delay=0; ihu_log(L"[bonjour] part 2: the phone is sent to the car's own receiver"); }
            if(part==1 && t>Third) {
                part=2; caller.delay=0;
                ihu_log(L"[bonjour] part 3: we take the number of the car's own receiver");
                drop(0);
                memcpy(pairing::me.mac,factory,6);        // in memory only
                session::makeMac();
                announce();
                Sleep(1000);
            }
        }
        // A phone that has been here and left is asked again after a while.
        if(joined) {
            caller=Caller{}; caller.delay=3000; caller.last=GetTickCount();
        } else if(stage==Ready && !stop && caller.due(GetTickCount())) {
            const bool yes=ask(part ? factory : pairing::me.mac);
            caller.result(GetTickCount(),yes);
        }
    }
    for(int i=0;i<Refs;i++) drop(i);
    return 0;
}
}
