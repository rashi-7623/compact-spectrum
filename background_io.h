#pragma once
#include "contrast.h"
static int backgroundDarkness=50,backgroundOpacity=100,backgroundEdited;
static E2Record backgroundRecord=E2_MISSING;
static E2Background backgroundValues(void){return (E2Background){backgroundDarkness,backgroundOpacity};}
static void setBackgroundValues(E2Background v,int edited){
    backgroundDarkness=v.darkness;backgroundOpacity=v.opacity;backgroundEdited|=edited;
}
static E2Record readBackgroundRecord(const WCHAR *file,const WCHAR *section,const WCHAR *key,E2Background *out){
    if(!out)return E2_OPAQUE;
    *out=e2_defaults();
    if(!file||!*file)return E2_MISSING;
    // Profile APIs alone return the default on inaccessible files. Do not
    // classify those bytes as an absent optional record.
    HANDLE readable=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(readable==INVALID_HANDLE_VALUE){
        DWORD error=GetLastError();
        return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND?E2_MISSING:E2_OPAQUE;
    }
    CloseHandle(readable);
    uint8_t wire[E2_RECORD_SIZE];
    if(GetPrivateProfileStructW(section,key,wire,sizeof wire,file)){
        E2Record status;*out=e2_decode(wire,sizeof wire,&status);return status;
    }
    WCHAR a[4],b[4];
    GetPrivateProfileStringW(section,key,L"~",a,ARRAYSIZE(a),file);
    GetPrivateProfileStringW(section,key,L"!",b,ARRAYSIZE(b),file);
    return a[0]==L'~'&&!a[1]&&b[0]==L'!'&&!b[1]?E2_MISSING:E2_OPAQUE;
}
static int writeBackgroundRecord(const WCHAR *file,const WCHAR *section,const WCHAR *key,E2Background v){
    E2Background old;E2Record status=readBackgroundRecord(file,section,key,&old);
    uint8_t wire[E2_RECORD_SIZE];
    return e2_encode(v,status,wire,sizeof wire)&&WritePrivateProfileStructW(section,key,wire,sizeof wire,file);
}
