@ Stage 35: entry hook of content::TextInputManager::UpdateTextInputState
@ (img+0x1c2d798, found from its TRACE_EVENT name string at img+0x235aaf).
@ The island placed by stage35_textinput_hook() jumps here with the original
@ arguments: r0 = TextInputManager*, r1 = RenderWidgetHostViewBase*,
@ r2 = const ui::mojom::TextInputState&. We record the state, then run the
@ two displaced instructions (push {r4-r7,lr}; add r7,sp,#12) and continue
@ at img+0x1c2d79c.
    .syntax unified
    .thumb
    .text
    .global vb_tis_hook
    .type vb_tis_hook,%function
    .thumb_func
vb_tis_hook:
    push {r0-r3,ip,lr}          @ 24 bytes: keeps 8-byte stack alignment
    mov r0,r1
    mov r1,r2
    bl vb_tis_note
    pop {r0-r3,ip,lr}
    push {r4,r5,r6,r7,lr}
    add r7,sp,#12
    ldr ip,=vb_tis_ret
    ldr pc,[ip]
    .ltorg
    .size vb_tis_hook,.-vb_tis_hook

    .data
    .align 2
    .global vb_tis_ret
vb_tis_ret: .word 0
