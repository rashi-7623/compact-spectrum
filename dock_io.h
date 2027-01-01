#pragma once
#include "dock_policy.h"
static DTVState dockTree;
static DTPPolicy dockPolicy;
static int dockOpaque,dockPersist,dockPolicyOpaque,dockPolicyKnown;
static void dropLegacyDock(void);
static void restoreDockRecord(const WCHAR *,const WCHAR *);
static int dockSnapshot(DTVState *);
static int readDockRecord(const WCHAR *file,const WCHAR *section,const WCHAR *key,DTVState *out) {
    if(!file||!*file)return 0;
    uint8_t wire[DT_WIRE_BYTES];
    if(GetPrivateProfileStructW(section,key,wire,sizeof wire,file))
        return dtv_decode(wire,sizeof wire,0,out)==DT_OK?1:-1;
    WCHAR a[4],b[4];
    GetPrivateProfileStringW(section,key,L"~",a,ARRAYSIZE(a),file);
    GetPrivateProfileStringW(section,key,L"!",b,ARRAYSIZE(b),file);
    return a[0]==L'~'&&!a[1]&&b[0]==L'!'&&!b[1]?0:-1;
}
static int writeDockRecord(const WCHAR *file,const WCHAR *section,const WCHAR *key,const DTVState *state) {
    DTVState previous;
    uint8_t wire[DT_WIRE_BYTES];
    return readDockRecord(file,section,key,&previous)>=0&&dtv_encode(state,wire)==DT_OK&&
           WritePrivateProfileStructW(section,key,wire,sizeof wire,file);
}

// DTP1 is optional and must bind the actual DTR2 bytes, never a DTR1
// converted in memory or a stale canonical source. Presence tests distinguish
// an absent key from malformed length, future version and literal sentinels.
static int readDockPolicy(const WCHAR *file,const WCHAR *treeSection,const WCHAR *treeKey,
                          const WCHAR *section,const WCHAR *key,const DTVState *tree,DTPPolicy *out){
    if(!file||!*file)return 0;
    uint8_t wire[DTP_WIRE_BYTES],raw[DT_WIRE_BYTES],expected[DT_WIRE_BYTES];
    if(GetPrivateProfileStructW(section,key,wire,sizeof wire,file)){
        if(!tree||!GetPrivateProfileStructW(treeSection,treeKey,raw,sizeof raw,file)||
           dtv_encode(tree,expected)!=DT_OK||memcmp(raw,expected,sizeof raw))return -1;
        return dtp_decode(tree,wire,sizeof wire,out)==DT_OK?1:-1;
    }
    WCHAR a[4],b[4];
    GetPrivateProfileStringW(section,key,L"~",a,ARRAYSIZE(a),file);
    GetPrivateProfileStringW(section,key,L"!",b,ARRAYSIZE(b),file);
    return a[0]==L'~'&&!a[1]&&b[0]==L'!'&&!b[1]?0:-1;
}
static int writeDockPair(const WCHAR *file,const WCHAR *treeSection,const WCHAR *treeKey,
                         const WCHAR *section,const WCHAR *key,const DTVState *tree,DTPPolicy policy,
                         int writePolicy,int preserveOpaque){
    DTVState old;DTPPolicy unused;
    int ts=readDockRecord(file,treeSection,treeKey,&old);
    if(ts<0)return 0;
    int ps=readDockPolicy(file,treeSection,treeKey,section,key,ts==1?&old:NULL,&unused);
    if(ps<0&&(!preserveOpaque||writePolicy))return 0;
    if(ps==1&&!writePolicy&&!preserveOpaque)return 0;
    if(!writeDockRecord(file,treeSection,treeKey,tree))return 0;
    if(!writePolicy)return 1;
    uint8_t wire[DTP_WIRE_BYTES];
    return dtp_encode(tree,policy,wire)==DT_OK&&WritePrivateProfileStructW(section,key,wire,sizeof wire,file);
}
