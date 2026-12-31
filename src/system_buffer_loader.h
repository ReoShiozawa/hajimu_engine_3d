/* Consumer of the public HajimuSystemBufferView ABI v1 (system 6f94be5).
 * Never load a module on behalf of guest code. Only borrow a reference to one
 * the host has already loaded and authorized; always release leases first. */
#pragma once
#include "hajimu_system_buffer_v1.h"
#include <string.h>
#include <math.h>
#include <stdbool.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef HMODULE SystemModuleHandle;
static SystemModuleHandle system_loaded_module(const char* path) {
    wchar_t wide[4096];
    if(!path||!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,4096))return NULL;
    wchar_t full[4096];
    DWORD count=GetFullPathNameW(wide,4096,full,NULL);
    if(!count||count>=4096)return NULL;
    HMODULE module=NULL;
    return GetModuleHandleExW(0,full,&module)?module:NULL;
}
#define SYSTEM_SYMBOL(h,name) GetProcAddress(h,name)
static void system_module_close(SystemModuleHandle module) {if(module)FreeLibrary(module);}
#else
#include <dlfcn.h>
#include <stdlib.h>
typedef void* SystemModuleHandle;
static SystemModuleHandle system_loaded_module(const char* path) {
#ifdef RTLD_NOLOAD
    char* full=path&&*path?realpath(path,NULL):NULL;
    if(!full)return NULL;
    SystemModuleHandle module=dlopen(full,RTLD_NOLOAD|RTLD_LAZY|RTLD_LOCAL);
    free(full);return module;
#else
    (void)path;return NULL; /* fail closed on systems without a non-loading lookup */
#endif
}
#define SYSTEM_SYMBOL(h,name) dlsym(h,name)
static void system_module_close(SystemModuleHandle module) {if(module)dlclose(module);}
#endif
typedef struct {
    SystemModuleHandle module;
    int (*acquire)(uint64_t,HajimuSystemBufferView*);
    int (*release)(uint64_t);
} SystemLeaseSource;
static bool system_lease_source(const char* path,SystemLeaseSource* s) {
    memset(s,0,sizeof(*s));s->module=system_loaded_module(path);
    if(!s->module)return false;
    s->acquire=(int(*)(uint64_t,HajimuSystemBufferView*))SYSTEM_SYMBOL(s->module,"hajimu_system_buffer_acquire_v1");
    s->release=(int(*)(uint64_t))SYSTEM_SYMBOL(s->module,"hajimu_system_buffer_release_v1");
    if(!s->acquire||!s->release){system_module_close(s->module);memset(s,0,sizeof(*s));return false;}
    return true;
}
static bool system_get_view(SystemLeaseSource* s,uint64_t id,HajimuSystemBufferView* v) {
    memset(v,0,sizeof(*v));v->abi_version=HAJIMU_SYSTEM_BUFFER_ABI;v->struct_size=sizeof(*v);
    if(!id||!s->acquire(id,v))return false;
    return true;
}
static bool system_put_view(SystemLeaseSource* s,HajimuSystemBufferView* v) {
    uint64_t token=v->token;v->token=0;
    return token?s->release(token)!=0:true;
}
/* The consumer demands exact contiguous dense rows. Strided, transposed,
 * opposite-endian, empty/malformed leases should be copied/repacked explicitly. */
static bool system_dense_view(const HajimuSystemBufferView* v,uint32_t dtype,
                               uint32_t rank,uint64_t item_bytes) {
    if(v->abi_version!=HAJIMU_SYSTEM_BUFFER_ABI||v->struct_size!=sizeof(*v)||v->dtype!=dtype||
        v->rank!=rank||rank<1||rank>8||v->item_bytes!=item_bytes||!v->data||!v->token||
        !v->elements||v->stride_bytes!=item_bytes)return false;
    const uint16_t one=1;uint32_t endian=*(const uint8_t*)&one?HSB_LITTLE:HSB_BIG;
    if(v->endian!=endian && item_bytes>1)return false;
    uint64_t stride=item_bytes;
    for(uint32_t i=rank;i>0;--i) {
        uint32_t d=i-1;
        if(!v->shape[d]||v->axis_stride_bytes[d]!=stride||v->shape[d]>SIZE_MAX/stride)return false;
        stride*=v->shape[d];
    }
    return v->elements==stride/item_bytes && (uintptr_t)v->data%item_bytes==0;
}
