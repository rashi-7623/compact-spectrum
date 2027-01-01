#pragma once
#include "dock_visible.h"
static DTVState dockTree;
static int dockOpaque,dockPersist;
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
