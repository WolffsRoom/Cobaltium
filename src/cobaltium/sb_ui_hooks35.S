@ Stage 35 browser UI: entry hooks placed by stage35_ui.inc.
@ vb_title_hook: content::WebContentsImpl::UpdateTitleForEntry (img+0x1ccc760,
@   found from the caller of its TRACE_EVENT helper img+0x1cd8874), arguments
@   r0 = WebContentsImpl*, r1 = NavigationEntry*, r2 = const std::u16string&.
@   Displaced: push {r4-r7,lr}; add r7,sp,#12.
@ vb_loadurl_hook: content::Shell::LoadURL (img+0x2d3d574, called by
@   Shell::CreateNewWindow img+0x2d3d516), r0 = Shell*, r1 = const GURL&.
@   Displaced: push {r4,r5,r7,lr}; add r7,sp,#8.
@ Both record their arguments (vb_title_note / vb_shell_note) and continue
@ in the original function after the 4 displaced bytes.
    .syntax unified
    .thumb
    .text
    .global vb_title_hook
    .type vb_title_hook,%function
    .thumb_func
vb_title_hook:
    push {r0-r3,ip,lr}
    bl vb_title_note
    pop {r0-r3,ip,lr}
    push {r4,r5,r6,r7,lr}
    add r7,sp,#12
    ldr ip,=vb_title_ret
    ldr pc,[ip]
    .ltorg
    .size vb_title_hook,.-vb_title_hook

    .global vb_loadurl_hook
    .type vb_loadurl_hook,%function
    .thumb_func
vb_loadurl_hook:
    push {r0-r3,ip,lr}
    bl vb_shell_note
    pop {r0-r3,ip,lr}
    push {r4,r5,r7,lr}
    add r7,sp,#8
    ldr ip,=vb_loadurl_ret
    ldr pc,[ip]
    .ltorg
    .size vb_loadurl_hook,.-vb_loadurl_hook

    .global vb_finish_hook
    .type vb_finish_hook,%function
    .thumb_func
@ entry of WebContentsImpl::DidFinishNavigation (img+0x1cc9930),
@ r0 = WebContentsImpl*, r1 = NavigationHandle*. Displaced: push {r4-r7,lr}; add r7,sp,#12.
vb_finish_hook:
    push {r0-r3,ip,lr}
    bl vb_finish_note
    pop {r0-r3,ip,lr}
    push {r4,r5,r6,r7,lr}
    add r7,sp,#12
    ldr ip,=vb_finish_ret
    ldr pc,[ip]
    .ltorg
    .size vb_finish_hook,.-vb_finish_hook

    .global vb_utfe_hook
    .type vb_utfe_hook,%function
    .thumb_func
@ WebContentsImpl::UpdateTitleForEntry (img+0x1ccc7d8): r0 = this,
@ r1 = NavigationEntry*, r2 = const std::u16string& title.
vb_utfe_hook:
    push {r0-r3,ip,lr}
    bl vb_utfe_note
    pop {r0-r3,ip,lr}
    push {r4,r5,r6,r7,lr}
    add r7,sp,#12
    ldr ip,=vb_utfe_ret
    ldr pc,[ip]
    .ltorg
    .size vb_utfe_hook,.-vb_utfe_hook

@ WebContentsImpl::DidStartLoading (img+0x1ccefcc) and DidStopLoading
@ (img+0x1ccf104), found from their TRACE_EVENT names; r0 = WebContentsImpl*.
@ Both begin with push {r4-r7,lr}; add r7,sp,#12.
    .global vb_lstart_hook
    .type vb_lstart_hook,%function
    .thumb_func
vb_lstart_hook:
    push {r0-r3,ip,lr}
    bl vb_lstart_note
    pop {r0-r3,ip,lr}
    push {r4,r5,r6,r7,lr}
    add r7,sp,#12
    ldr ip,=vb_lstart_ret
    ldr pc,[ip]
    .ltorg
    .size vb_lstart_hook,.-vb_lstart_hook

    .global vb_lstop_hook
    .type vb_lstop_hook,%function
    .thumb_func
vb_lstop_hook:
    push {r0-r3,ip,lr}
    bl vb_lstop_note
    pop {r0-r3,ip,lr}
    push {r4,r5,r6,r7,lr}
    add r7,sp,#12
    ldr ip,=vb_lstop_ret
    ldr pc,[ip]
    .ltorg
    .size vb_lstop_hook,.-vb_lstop_hook

    .data
    .align 2
    .global vb_lstart_ret
vb_lstart_ret: .word 0
    .global vb_lstop_ret
vb_lstop_ret: .word 0
    .global vb_utfe_ret
vb_utfe_ret: .word 0
    .global vb_finish_ret
vb_finish_ret: .word 0
    .global vb_title_ret
vb_title_ret: .word 0
    .global vb_loadurl_ret
vb_loadurl_ret: .word 0
