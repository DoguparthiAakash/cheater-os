/* SPDX-License-Identifier: Apache-2.0
 * Firmware display adapter for Velocity. Never exits boot services, accesses
 * storage, or loads XNU. The normal XNU loader remains a separate application.
 */
#include <efi.h>
#include <efilib.h>
#include <efipoint.h>
#include <efiser.h>
#include "velocity.h"

_Static_assert(sizeof(VPixel)==sizeof(EFI_GRAPHICS_OUTPUT_BLT_PIXEL), "GOP pixel ABI");

static EFI_STATUS paint(EFI_GRAPHICS_OUTPUT_PROTOCOL *gop,VCanvas *canvas,const VState *state) {
    velocity_render(canvas,state);
    return uefi_call_wrapper(gop->Blt,10,gop,(EFI_GRAPHICS_OUTPUT_BLT_PIXEL*)canvas->pixels,
        EfiBltBufferToVideo,0,0,0,0,(UINTN)canvas->width,(UINTN)canvas->height,(UINTN)canvas->stride*sizeof(VPixel));
}
static int suitable(const EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *m) {
    return m && m->HorizontalResolution>=640 && m->VerticalResolution>=480 &&
        m->HorizontalResolution<=1920 && m->VerticalResolution<=1200;
}
static EFI_STATUS ensure_mode(EFI_GRAPHICS_OUTPUT_PROTOCOL *gop) {
    if(gop->Mode && suitable(gop->Mode->Info)) return EFI_SUCCESS;
    if(!gop->Mode) return EFI_UNSUPPORTED;
    for(UINT32 i=0;i<gop->Mode->MaxMode;i++) {
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info=NULL;UINTN length=0;
        EFI_STATUS status=uefi_call_wrapper(gop->QueryMode,4,gop,i,&length,&info);
        if(EFI_ERROR(status)||!info)continue;
        int ok=suitable(info);
        uefi_call_wrapper(BS->FreePool,1,info);
        if(ok&&!EFI_ERROR(uefi_call_wrapper(gop->SetMode,2,gop,i)))return EFI_SUCCESS;
    }
    return EFI_UNSUPPORTED;
}
static void key_event(VState *state, EFI_INPUT_KEY key) {
    if(key.UnicodeChar>='1'&&key.UnicodeChar<='4')state->page=(VPage)(key.UnicodeChar-'1');
    else if(key.ScanCode==SCAN_ESC)velocity_key(state,V_EXIT);
    else if(key.ScanCode==SCAN_LEFT||key.ScanCode==SCAN_UP)velocity_key(state,V_PREV);
    else if(key.ScanCode==SCAN_RIGHT||key.ScanCode==SCAN_DOWN||key.UnicodeChar=='\t')velocity_key(state,V_NEXT);
    else if(key.UnicodeChar=='t'||key.UnicodeChar=='T')velocity_key(state,V_THEME);
    else if(key.UnicodeChar=='\r')velocity_key(state,V_SELECT);
}
static int move_axis(int current,INT32 change,UINT64 resolution,int limit) {
    /* Resolution is counts/mm. Preserve low-speed motion and cap large deltas. */
    INT64 divisor=resolution>16?(INT64)(resolution/16):1;
    INT64 delta=(INT64)change/divisor;
    if(!delta&&change)delta=change>0?1:-1;
    INT64 result=(INT64)current+delta;
    return result<0?0:result>=limit?limit-1:(int)result;
}
static void log_ready(void) {
    EFI_SERIAL_IO_PROTOCOL *serial=NULL;
    if(!EFI_ERROR(uefi_call_wrapper(BS->LocateProtocol,3,&SerialIoProtocol,NULL,(void**)&serial))&&serial) {
        char msg[]="VELOCITY_GUI_READY\r\n";UINTN size=sizeof(msg)-1;
        uefi_call_wrapper(serial->Write,3,serial,&size,msg);
    }
}
EFI_STATUS efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st) {
    InitializeLib(image,st);
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop=NULL;
    EFI_SIMPLE_POINTER_PROTOCOL *pointer=NULL;
    EFI_STATUS status=uefi_call_wrapper(BS->LocateProtocol,3,&GraphicsOutputProtocol,NULL,(void**)&gop);
    if(EFI_ERROR(status)||!gop) { Print(L"Velocity requires UEFI graphics output.\r\n");return EFI_UNSUPPORTED; }
    UINT32 old_mode=gop->Mode?gop->Mode->Mode:0;
    status=ensure_mode(gop);
    if(EFI_ERROR(status)||!suitable(gop->Mode->Info)) { Print(L"No supported Velocity display mode (640x480 to 1920x1200).\r\n");return EFI_UNSUPPORTED; }
    int width=(int)gop->Mode->Info->HorizontalResolution,height=(int)gop->Mode->Info->VerticalResolution;
    size_t size=(size_t)width*height*sizeof(VPixel);
    VPixel *pixels=NULL;
    status=uefi_call_wrapper(BS->AllocatePool,3,EfiLoaderData,size,(void**)&pixels);
    if(EFI_ERROR(status))return status;
    if(!st->ConIn||!st->ConIn->WaitForKey) { status=EFI_UNSUPPORTED; goto cleanup; }
    if(EFI_ERROR(uefi_call_wrapper(BS->LocateProtocol,3,&SimplePointerProtocol,NULL,(void**)&pointer))||
        !pointer||!pointer->WaitForInput||!pointer->Mode)pointer=NULL;
    VCanvas canvas={pixels,width,height,width};
    VState state;velocity_init(&state,width,height,st->Hdr.Revision>>16,st->Hdr.Revision&0xffff,pointer!=NULL);
    EFI_EVENT events[2]={st->ConIn->WaitForKey,pointer?pointer->WaitForInput:NULL};
    int left_down=0;
    if(st->ConOut)uefi_call_wrapper(st->ConOut->EnableCursor,2,st->ConOut,FALSE);
    status=paint(gop,&canvas,&state);
    if(!EFI_ERROR(status))log_ready();
    while(!EFI_ERROR(status)&&!state.leave) {
        UINTN index=0;
        status=uefi_call_wrapper(BS->WaitForEvent,3,pointer?2:1,events,&index);
        if(EFI_ERROR(status))break;
        if(index==0) {
            EFI_INPUT_KEY key;
            if(!EFI_ERROR(uefi_call_wrapper(st->ConIn->ReadKeyStroke,2,st->ConIn,&key)))key_event(&state,key);
        } else if(pointer&&index==1) {
            EFI_SIMPLE_POINTER_STATE motion;
            if(!EFI_ERROR(uefi_call_wrapper(pointer->GetState,2,pointer,&motion))) {
                state.cursor_x=move_axis(state.cursor_x,motion.RelativeMovementX,pointer->Mode->ResolutionX,width);
                state.cursor_y=move_axis(state.cursor_y,motion.RelativeMovementY,pointer->Mode->ResolutionY,height);
                if(motion.LeftButton&&!left_down)velocity_click(&state,state.cursor_x,state.cursor_y);
                left_down=motion.LeftButton;
            }
        }
        if(!state.leave)status=paint(gop,&canvas,&state);
    }
cleanup:
    uefi_call_wrapper(BS->FreePool,1,pixels);
    if(gop->Mode->Mode!=old_mode)uefi_call_wrapper(gop->SetMode,2,gop,old_mode);
    if(st->ConOut) {
        uefi_call_wrapper(st->ConOut->ClearScreen,1,st->ConOut);
        uefi_call_wrapper(st->ConOut->EnableCursor,2,st->ConOut,TRUE);
    }
    return status;
}
