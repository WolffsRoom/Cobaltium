/* Stage 32: import call tracer (generated). Each JUMP_SLOT bound to a real
 * implementation points to vb_trace_N, which records (N, caller) and then
 * tail-jumps to vb_trace_targets[N] with r0-r3, d0-d7, sp and lr intact,
 * so stack arguments (e.g. pread's 64-bit offset) are preserved. */
  .syntax unified
  .eabi_attribute Tag_ABI_enum_size, 2
  .eabi_attribute Tag_ABI_VFP_args, 1
  .thumb
  .text
  .align 2
  .global vb_trace_common
  .type vb_trace_common,%function
  .thumb_func
vb_trace_common:
  push {r0}
  movw r0,#:lower16:vb_trace_on
  movt r0,#:upper16:vb_trace_on
  ldr r0,[r0]
  cbz r0,1f
  pop {r0}
  push {r0-r3,ip,lr}
  mov r2,sp
  vpush {d0-d7}
  mov r0,ip
  mov r1,lr
  bl vb_trace_rec
  vpop {d0-d7}
  pop {r0-r3,ip,lr}
  push {r0}
1:
  movw r0,#:lower16:vb_trace_targets
  movt r0,#:upper16:vb_trace_targets
  ldr ip,[r0,ip,lsl #2]
  pop {r0}
  bx ip
  .size vb_trace_common,.-vb_trace_common
  .global vb_trace_0
  .type vb_trace_0,%function
  .thumb_func
vb_trace_0:
  movw ip,#0
  b.w vb_trace_common
  .size vb_trace_0,.-vb_trace_0
  .global vb_trace_1
  .type vb_trace_1,%function
  .thumb_func
vb_trace_1:
  movw ip,#1
  b.w vb_trace_common
  .size vb_trace_1,.-vb_trace_1
  .global vb_trace_2
  .type vb_trace_2,%function
  .thumb_func
vb_trace_2:
  movw ip,#2
  b.w vb_trace_common
  .size vb_trace_2,.-vb_trace_2
  .global vb_trace_3
  .type vb_trace_3,%function
  .thumb_func
vb_trace_3:
  movw ip,#3
  b.w vb_trace_common
  .size vb_trace_3,.-vb_trace_3
  .global vb_trace_4
  .type vb_trace_4,%function
  .thumb_func
vb_trace_4:
  movw ip,#4
  b.w vb_trace_common
  .size vb_trace_4,.-vb_trace_4
  .global vb_trace_5
  .type vb_trace_5,%function
  .thumb_func
vb_trace_5:
  movw ip,#5
  b.w vb_trace_common
  .size vb_trace_5,.-vb_trace_5
  .global vb_trace_6
  .type vb_trace_6,%function
  .thumb_func
vb_trace_6:
  movw ip,#6
  b.w vb_trace_common
  .size vb_trace_6,.-vb_trace_6
  .global vb_trace_7
  .type vb_trace_7,%function
  .thumb_func
vb_trace_7:
  movw ip,#7
  b.w vb_trace_common
  .size vb_trace_7,.-vb_trace_7
  .global vb_trace_8
  .type vb_trace_8,%function
  .thumb_func
vb_trace_8:
  movw ip,#8
  b.w vb_trace_common
  .size vb_trace_8,.-vb_trace_8
  .global vb_trace_9
  .type vb_trace_9,%function
  .thumb_func
vb_trace_9:
  movw ip,#9
  b.w vb_trace_common
  .size vb_trace_9,.-vb_trace_9
  .global vb_trace_10
  .type vb_trace_10,%function
  .thumb_func
vb_trace_10:
  movw ip,#10
  b.w vb_trace_common
  .size vb_trace_10,.-vb_trace_10
  .global vb_trace_11
  .type vb_trace_11,%function
  .thumb_func
vb_trace_11:
  movw ip,#11
  b.w vb_trace_common
  .size vb_trace_11,.-vb_trace_11
  .global vb_trace_12
  .type vb_trace_12,%function
  .thumb_func
vb_trace_12:
  movw ip,#12
  b.w vb_trace_common
  .size vb_trace_12,.-vb_trace_12
  .global vb_trace_13
  .type vb_trace_13,%function
  .thumb_func
vb_trace_13:
  movw ip,#13
  b.w vb_trace_common
  .size vb_trace_13,.-vb_trace_13
  .global vb_trace_14
  .type vb_trace_14,%function
  .thumb_func
vb_trace_14:
  movw ip,#14
  b.w vb_trace_common
  .size vb_trace_14,.-vb_trace_14
  .global vb_trace_15
  .type vb_trace_15,%function
  .thumb_func
vb_trace_15:
  movw ip,#15
  b.w vb_trace_common
  .size vb_trace_15,.-vb_trace_15
  .global vb_trace_16
  .type vb_trace_16,%function
  .thumb_func
vb_trace_16:
  movw ip,#16
  b.w vb_trace_common
  .size vb_trace_16,.-vb_trace_16
  .global vb_trace_17
  .type vb_trace_17,%function
  .thumb_func
vb_trace_17:
  movw ip,#17
  b.w vb_trace_common
  .size vb_trace_17,.-vb_trace_17
  .global vb_trace_18
  .type vb_trace_18,%function
  .thumb_func
vb_trace_18:
  movw ip,#18
  b.w vb_trace_common
  .size vb_trace_18,.-vb_trace_18
  .global vb_trace_19
  .type vb_trace_19,%function
  .thumb_func
vb_trace_19:
  movw ip,#19
  b.w vb_trace_common
  .size vb_trace_19,.-vb_trace_19
  .global vb_trace_20
  .type vb_trace_20,%function
  .thumb_func
vb_trace_20:
  movw ip,#20
  b.w vb_trace_common
  .size vb_trace_20,.-vb_trace_20
  .global vb_trace_21
  .type vb_trace_21,%function
  .thumb_func
vb_trace_21:
  movw ip,#21
  b.w vb_trace_common
  .size vb_trace_21,.-vb_trace_21
  .global vb_trace_22
  .type vb_trace_22,%function
  .thumb_func
vb_trace_22:
  movw ip,#22
  b.w vb_trace_common
  .size vb_trace_22,.-vb_trace_22
  .global vb_trace_23
  .type vb_trace_23,%function
  .thumb_func
vb_trace_23:
  movw ip,#23
  b.w vb_trace_common
  .size vb_trace_23,.-vb_trace_23
  .global vb_trace_24
  .type vb_trace_24,%function
  .thumb_func
vb_trace_24:
  movw ip,#24
  b.w vb_trace_common
  .size vb_trace_24,.-vb_trace_24
  .global vb_trace_25
  .type vb_trace_25,%function
  .thumb_func
vb_trace_25:
  movw ip,#25
  b.w vb_trace_common
  .size vb_trace_25,.-vb_trace_25
  .global vb_trace_26
  .type vb_trace_26,%function
  .thumb_func
vb_trace_26:
  movw ip,#26
  b.w vb_trace_common
  .size vb_trace_26,.-vb_trace_26
  .global vb_trace_27
  .type vb_trace_27,%function
  .thumb_func
vb_trace_27:
  movw ip,#27
  b.w vb_trace_common
  .size vb_trace_27,.-vb_trace_27
  .global vb_trace_28
  .type vb_trace_28,%function
  .thumb_func
vb_trace_28:
  movw ip,#28
  b.w vb_trace_common
  .size vb_trace_28,.-vb_trace_28
  .global vb_trace_29
  .type vb_trace_29,%function
  .thumb_func
vb_trace_29:
  movw ip,#29
  b.w vb_trace_common
  .size vb_trace_29,.-vb_trace_29
  .global vb_trace_30
  .type vb_trace_30,%function
  .thumb_func
vb_trace_30:
  movw ip,#30
  b.w vb_trace_common
  .size vb_trace_30,.-vb_trace_30
  .global vb_trace_31
  .type vb_trace_31,%function
  .thumb_func
vb_trace_31:
  movw ip,#31
  b.w vb_trace_common
  .size vb_trace_31,.-vb_trace_31
  .global vb_trace_32
  .type vb_trace_32,%function
  .thumb_func
vb_trace_32:
  movw ip,#32
  b.w vb_trace_common
  .size vb_trace_32,.-vb_trace_32
  .global vb_trace_33
  .type vb_trace_33,%function
  .thumb_func
vb_trace_33:
  movw ip,#33
  b.w vb_trace_common
  .size vb_trace_33,.-vb_trace_33
  .global vb_trace_34
  .type vb_trace_34,%function
  .thumb_func
vb_trace_34:
  movw ip,#34
  b.w vb_trace_common
  .size vb_trace_34,.-vb_trace_34
  .global vb_trace_35
  .type vb_trace_35,%function
  .thumb_func
vb_trace_35:
  movw ip,#35
  b.w vb_trace_common
  .size vb_trace_35,.-vb_trace_35
  .global vb_trace_36
  .type vb_trace_36,%function
  .thumb_func
vb_trace_36:
  movw ip,#36
  b.w vb_trace_common
  .size vb_trace_36,.-vb_trace_36
  .global vb_trace_37
  .type vb_trace_37,%function
  .thumb_func
vb_trace_37:
  movw ip,#37
  b.w vb_trace_common
  .size vb_trace_37,.-vb_trace_37
  .global vb_trace_38
  .type vb_trace_38,%function
  .thumb_func
vb_trace_38:
  movw ip,#38
  b.w vb_trace_common
  .size vb_trace_38,.-vb_trace_38
  .global vb_trace_39
  .type vb_trace_39,%function
  .thumb_func
vb_trace_39:
  movw ip,#39
  b.w vb_trace_common
  .size vb_trace_39,.-vb_trace_39
  .global vb_trace_40
  .type vb_trace_40,%function
  .thumb_func
vb_trace_40:
  movw ip,#40
  b.w vb_trace_common
  .size vb_trace_40,.-vb_trace_40
  .global vb_trace_41
  .type vb_trace_41,%function
  .thumb_func
vb_trace_41:
  movw ip,#41
  b.w vb_trace_common
  .size vb_trace_41,.-vb_trace_41
  .global vb_trace_42
  .type vb_trace_42,%function
  .thumb_func
vb_trace_42:
  movw ip,#42
  b.w vb_trace_common
  .size vb_trace_42,.-vb_trace_42
  .global vb_trace_43
  .type vb_trace_43,%function
  .thumb_func
vb_trace_43:
  movw ip,#43
  b.w vb_trace_common
  .size vb_trace_43,.-vb_trace_43
  .global vb_trace_44
  .type vb_trace_44,%function
  .thumb_func
vb_trace_44:
  movw ip,#44
  b.w vb_trace_common
  .size vb_trace_44,.-vb_trace_44
  .global vb_trace_45
  .type vb_trace_45,%function
  .thumb_func
vb_trace_45:
  movw ip,#45
  b.w vb_trace_common
  .size vb_trace_45,.-vb_trace_45
  .global vb_trace_46
  .type vb_trace_46,%function
  .thumb_func
vb_trace_46:
  movw ip,#46
  b.w vb_trace_common
  .size vb_trace_46,.-vb_trace_46
  .global vb_trace_47
  .type vb_trace_47,%function
  .thumb_func
vb_trace_47:
  movw ip,#47
  b.w vb_trace_common
  .size vb_trace_47,.-vb_trace_47
  .global vb_trace_48
  .type vb_trace_48,%function
  .thumb_func
vb_trace_48:
  movw ip,#48
  b.w vb_trace_common
  .size vb_trace_48,.-vb_trace_48
  .global vb_trace_49
  .type vb_trace_49,%function
  .thumb_func
vb_trace_49:
  movw ip,#49
  b.w vb_trace_common
  .size vb_trace_49,.-vb_trace_49
  .global vb_trace_50
  .type vb_trace_50,%function
  .thumb_func
vb_trace_50:
  movw ip,#50
  b.w vb_trace_common
  .size vb_trace_50,.-vb_trace_50
  .global vb_trace_51
  .type vb_trace_51,%function
  .thumb_func
vb_trace_51:
  movw ip,#51
  b.w vb_trace_common
  .size vb_trace_51,.-vb_trace_51
  .global vb_trace_52
  .type vb_trace_52,%function
  .thumb_func
vb_trace_52:
  movw ip,#52
  b.w vb_trace_common
  .size vb_trace_52,.-vb_trace_52
  .global vb_trace_53
  .type vb_trace_53,%function
  .thumb_func
vb_trace_53:
  movw ip,#53
  b.w vb_trace_common
  .size vb_trace_53,.-vb_trace_53
  .global vb_trace_54
  .type vb_trace_54,%function
  .thumb_func
vb_trace_54:
  movw ip,#54
  b.w vb_trace_common
  .size vb_trace_54,.-vb_trace_54
  .global vb_trace_55
  .type vb_trace_55,%function
  .thumb_func
vb_trace_55:
  movw ip,#55
  b.w vb_trace_common
  .size vb_trace_55,.-vb_trace_55
  .global vb_trace_56
  .type vb_trace_56,%function
  .thumb_func
vb_trace_56:
  movw ip,#56
  b.w vb_trace_common
  .size vb_trace_56,.-vb_trace_56
  .global vb_trace_57
  .type vb_trace_57,%function
  .thumb_func
vb_trace_57:
  movw ip,#57
  b.w vb_trace_common
  .size vb_trace_57,.-vb_trace_57
  .global vb_trace_58
  .type vb_trace_58,%function
  .thumb_func
vb_trace_58:
  movw ip,#58
  b.w vb_trace_common
  .size vb_trace_58,.-vb_trace_58
  .global vb_trace_59
  .type vb_trace_59,%function
  .thumb_func
vb_trace_59:
  movw ip,#59
  b.w vb_trace_common
  .size vb_trace_59,.-vb_trace_59
  .global vb_trace_60
  .type vb_trace_60,%function
  .thumb_func
vb_trace_60:
  movw ip,#60
  b.w vb_trace_common
  .size vb_trace_60,.-vb_trace_60
  .global vb_trace_61
  .type vb_trace_61,%function
  .thumb_func
vb_trace_61:
  movw ip,#61
  b.w vb_trace_common
  .size vb_trace_61,.-vb_trace_61
  .global vb_trace_62
  .type vb_trace_62,%function
  .thumb_func
vb_trace_62:
  movw ip,#62
  b.w vb_trace_common
  .size vb_trace_62,.-vb_trace_62
  .global vb_trace_63
  .type vb_trace_63,%function
  .thumb_func
vb_trace_63:
  movw ip,#63
  b.w vb_trace_common
  .size vb_trace_63,.-vb_trace_63
  .global vb_trace_64
  .type vb_trace_64,%function
  .thumb_func
vb_trace_64:
  movw ip,#64
  b.w vb_trace_common
  .size vb_trace_64,.-vb_trace_64
  .global vb_trace_65
  .type vb_trace_65,%function
  .thumb_func
vb_trace_65:
  movw ip,#65
  b.w vb_trace_common
  .size vb_trace_65,.-vb_trace_65
  .global vb_trace_66
  .type vb_trace_66,%function
  .thumb_func
vb_trace_66:
  movw ip,#66
  b.w vb_trace_common
  .size vb_trace_66,.-vb_trace_66
  .global vb_trace_67
  .type vb_trace_67,%function
  .thumb_func
vb_trace_67:
  movw ip,#67
  b.w vb_trace_common
  .size vb_trace_67,.-vb_trace_67
  .global vb_trace_68
  .type vb_trace_68,%function
  .thumb_func
vb_trace_68:
  movw ip,#68
  b.w vb_trace_common
  .size vb_trace_68,.-vb_trace_68
  .global vb_trace_69
  .type vb_trace_69,%function
  .thumb_func
vb_trace_69:
  movw ip,#69
  b.w vb_trace_common
  .size vb_trace_69,.-vb_trace_69
  .global vb_trace_70
  .type vb_trace_70,%function
  .thumb_func
vb_trace_70:
  movw ip,#70
  b.w vb_trace_common
  .size vb_trace_70,.-vb_trace_70
  .global vb_trace_71
  .type vb_trace_71,%function
  .thumb_func
vb_trace_71:
  movw ip,#71
  b.w vb_trace_common
  .size vb_trace_71,.-vb_trace_71
  .global vb_trace_72
  .type vb_trace_72,%function
  .thumb_func
vb_trace_72:
  movw ip,#72
  b.w vb_trace_common
  .size vb_trace_72,.-vb_trace_72
  .global vb_trace_73
  .type vb_trace_73,%function
  .thumb_func
vb_trace_73:
  movw ip,#73
  b.w vb_trace_common
  .size vb_trace_73,.-vb_trace_73
  .global vb_trace_74
  .type vb_trace_74,%function
  .thumb_func
vb_trace_74:
  movw ip,#74
  b.w vb_trace_common
  .size vb_trace_74,.-vb_trace_74
  .global vb_trace_75
  .type vb_trace_75,%function
  .thumb_func
vb_trace_75:
  movw ip,#75
  b.w vb_trace_common
  .size vb_trace_75,.-vb_trace_75
  .global vb_trace_76
  .type vb_trace_76,%function
  .thumb_func
vb_trace_76:
  movw ip,#76
  b.w vb_trace_common
  .size vb_trace_76,.-vb_trace_76
  .global vb_trace_77
  .type vb_trace_77,%function
  .thumb_func
vb_trace_77:
  movw ip,#77
  b.w vb_trace_common
  .size vb_trace_77,.-vb_trace_77
  .global vb_trace_78
  .type vb_trace_78,%function
  .thumb_func
vb_trace_78:
  movw ip,#78
  b.w vb_trace_common
  .size vb_trace_78,.-vb_trace_78
  .global vb_trace_79
  .type vb_trace_79,%function
  .thumb_func
vb_trace_79:
  movw ip,#79
  b.w vb_trace_common
  .size vb_trace_79,.-vb_trace_79
  .global vb_trace_80
  .type vb_trace_80,%function
  .thumb_func
vb_trace_80:
  movw ip,#80
  b.w vb_trace_common
  .size vb_trace_80,.-vb_trace_80
  .global vb_trace_81
  .type vb_trace_81,%function
  .thumb_func
vb_trace_81:
  movw ip,#81
  b.w vb_trace_common
  .size vb_trace_81,.-vb_trace_81
  .global vb_trace_82
  .type vb_trace_82,%function
  .thumb_func
vb_trace_82:
  movw ip,#82
  b.w vb_trace_common
  .size vb_trace_82,.-vb_trace_82
  .global vb_trace_83
  .type vb_trace_83,%function
  .thumb_func
vb_trace_83:
  movw ip,#83
  b.w vb_trace_common
  .size vb_trace_83,.-vb_trace_83
  .global vb_trace_84
  .type vb_trace_84,%function
  .thumb_func
vb_trace_84:
  movw ip,#84
  b.w vb_trace_common
  .size vb_trace_84,.-vb_trace_84
  .global vb_trace_85
  .type vb_trace_85,%function
  .thumb_func
vb_trace_85:
  movw ip,#85
  b.w vb_trace_common
  .size vb_trace_85,.-vb_trace_85
  .global vb_trace_86
  .type vb_trace_86,%function
  .thumb_func
vb_trace_86:
  movw ip,#86
  b.w vb_trace_common
  .size vb_trace_86,.-vb_trace_86
  .global vb_trace_87
  .type vb_trace_87,%function
  .thumb_func
vb_trace_87:
  movw ip,#87
  b.w vb_trace_common
  .size vb_trace_87,.-vb_trace_87
  .global vb_trace_88
  .type vb_trace_88,%function
  .thumb_func
vb_trace_88:
  movw ip,#88
  b.w vb_trace_common
  .size vb_trace_88,.-vb_trace_88
  .global vb_trace_89
  .type vb_trace_89,%function
  .thumb_func
vb_trace_89:
  movw ip,#89
  b.w vb_trace_common
  .size vb_trace_89,.-vb_trace_89
  .global vb_trace_90
  .type vb_trace_90,%function
  .thumb_func
vb_trace_90:
  movw ip,#90
  b.w vb_trace_common
  .size vb_trace_90,.-vb_trace_90
  .global vb_trace_91
  .type vb_trace_91,%function
  .thumb_func
vb_trace_91:
  movw ip,#91
  b.w vb_trace_common
  .size vb_trace_91,.-vb_trace_91
  .global vb_trace_92
  .type vb_trace_92,%function
  .thumb_func
vb_trace_92:
  movw ip,#92
  b.w vb_trace_common
  .size vb_trace_92,.-vb_trace_92
  .global vb_trace_93
  .type vb_trace_93,%function
  .thumb_func
vb_trace_93:
  movw ip,#93
  b.w vb_trace_common
  .size vb_trace_93,.-vb_trace_93
  .global vb_trace_94
  .type vb_trace_94,%function
  .thumb_func
vb_trace_94:
  movw ip,#94
  b.w vb_trace_common
  .size vb_trace_94,.-vb_trace_94
  .global vb_trace_95
  .type vb_trace_95,%function
  .thumb_func
vb_trace_95:
  movw ip,#95
  b.w vb_trace_common
  .size vb_trace_95,.-vb_trace_95
  .global vb_trace_96
  .type vb_trace_96,%function
  .thumb_func
vb_trace_96:
  movw ip,#96
  b.w vb_trace_common
  .size vb_trace_96,.-vb_trace_96
  .global vb_trace_97
  .type vb_trace_97,%function
  .thumb_func
vb_trace_97:
  movw ip,#97
  b.w vb_trace_common
  .size vb_trace_97,.-vb_trace_97
  .global vb_trace_98
  .type vb_trace_98,%function
  .thumb_func
vb_trace_98:
  movw ip,#98
  b.w vb_trace_common
  .size vb_trace_98,.-vb_trace_98
  .global vb_trace_99
  .type vb_trace_99,%function
  .thumb_func
vb_trace_99:
  movw ip,#99
  b.w vb_trace_common
  .size vb_trace_99,.-vb_trace_99
  .global vb_trace_100
  .type vb_trace_100,%function
  .thumb_func
vb_trace_100:
  movw ip,#100
  b.w vb_trace_common
  .size vb_trace_100,.-vb_trace_100
  .global vb_trace_101
  .type vb_trace_101,%function
  .thumb_func
vb_trace_101:
  movw ip,#101
  b.w vb_trace_common
  .size vb_trace_101,.-vb_trace_101
  .global vb_trace_102
  .type vb_trace_102,%function
  .thumb_func
vb_trace_102:
  movw ip,#102
  b.w vb_trace_common
  .size vb_trace_102,.-vb_trace_102
  .global vb_trace_103
  .type vb_trace_103,%function
  .thumb_func
vb_trace_103:
  movw ip,#103
  b.w vb_trace_common
  .size vb_trace_103,.-vb_trace_103
  .global vb_trace_104
  .type vb_trace_104,%function
  .thumb_func
vb_trace_104:
  movw ip,#104
  b.w vb_trace_common
  .size vb_trace_104,.-vb_trace_104
  .global vb_trace_105
  .type vb_trace_105,%function
  .thumb_func
vb_trace_105:
  movw ip,#105
  b.w vb_trace_common
  .size vb_trace_105,.-vb_trace_105
  .global vb_trace_106
  .type vb_trace_106,%function
  .thumb_func
vb_trace_106:
  movw ip,#106
  b.w vb_trace_common
  .size vb_trace_106,.-vb_trace_106
  .global vb_trace_107
  .type vb_trace_107,%function
  .thumb_func
vb_trace_107:
  movw ip,#107
  b.w vb_trace_common
  .size vb_trace_107,.-vb_trace_107
  .global vb_trace_108
  .type vb_trace_108,%function
  .thumb_func
vb_trace_108:
  movw ip,#108
  b.w vb_trace_common
  .size vb_trace_108,.-vb_trace_108
  .global vb_trace_109
  .type vb_trace_109,%function
  .thumb_func
vb_trace_109:
  movw ip,#109
  b.w vb_trace_common
  .size vb_trace_109,.-vb_trace_109
  .global vb_trace_110
  .type vb_trace_110,%function
  .thumb_func
vb_trace_110:
  movw ip,#110
  b.w vb_trace_common
  .size vb_trace_110,.-vb_trace_110
  .global vb_trace_111
  .type vb_trace_111,%function
  .thumb_func
vb_trace_111:
  movw ip,#111
  b.w vb_trace_common
  .size vb_trace_111,.-vb_trace_111
  .global vb_trace_112
  .type vb_trace_112,%function
  .thumb_func
vb_trace_112:
  movw ip,#112
  b.w vb_trace_common
  .size vb_trace_112,.-vb_trace_112
  .global vb_trace_113
  .type vb_trace_113,%function
  .thumb_func
vb_trace_113:
  movw ip,#113
  b.w vb_trace_common
  .size vb_trace_113,.-vb_trace_113
  .global vb_trace_114
  .type vb_trace_114,%function
  .thumb_func
vb_trace_114:
  movw ip,#114
  b.w vb_trace_common
  .size vb_trace_114,.-vb_trace_114
  .global vb_trace_115
  .type vb_trace_115,%function
  .thumb_func
vb_trace_115:
  movw ip,#115
  b.w vb_trace_common
  .size vb_trace_115,.-vb_trace_115
  .global vb_trace_116
  .type vb_trace_116,%function
  .thumb_func
vb_trace_116:
  movw ip,#116
  b.w vb_trace_common
  .size vb_trace_116,.-vb_trace_116
  .global vb_trace_117
  .type vb_trace_117,%function
  .thumb_func
vb_trace_117:
  movw ip,#117
  b.w vb_trace_common
  .size vb_trace_117,.-vb_trace_117
  .global vb_trace_118
  .type vb_trace_118,%function
  .thumb_func
vb_trace_118:
  movw ip,#118
  b.w vb_trace_common
  .size vb_trace_118,.-vb_trace_118
  .global vb_trace_119
  .type vb_trace_119,%function
  .thumb_func
vb_trace_119:
  movw ip,#119
  b.w vb_trace_common
  .size vb_trace_119,.-vb_trace_119
  .global vb_trace_120
  .type vb_trace_120,%function
  .thumb_func
vb_trace_120:
  movw ip,#120
  b.w vb_trace_common
  .size vb_trace_120,.-vb_trace_120
  .global vb_trace_121
  .type vb_trace_121,%function
  .thumb_func
vb_trace_121:
  movw ip,#121
  b.w vb_trace_common
  .size vb_trace_121,.-vb_trace_121
  .global vb_trace_122
  .type vb_trace_122,%function
  .thumb_func
vb_trace_122:
  movw ip,#122
  b.w vb_trace_common
  .size vb_trace_122,.-vb_trace_122
  .global vb_trace_123
  .type vb_trace_123,%function
  .thumb_func
vb_trace_123:
  movw ip,#123
  b.w vb_trace_common
  .size vb_trace_123,.-vb_trace_123
  .global vb_trace_124
  .type vb_trace_124,%function
  .thumb_func
vb_trace_124:
  movw ip,#124
  b.w vb_trace_common
  .size vb_trace_124,.-vb_trace_124
  .global vb_trace_125
  .type vb_trace_125,%function
  .thumb_func
vb_trace_125:
  movw ip,#125
  b.w vb_trace_common
  .size vb_trace_125,.-vb_trace_125
  .global vb_trace_126
  .type vb_trace_126,%function
  .thumb_func
vb_trace_126:
  movw ip,#126
  b.w vb_trace_common
  .size vb_trace_126,.-vb_trace_126
  .global vb_trace_127
  .type vb_trace_127,%function
  .thumb_func
vb_trace_127:
  movw ip,#127
  b.w vb_trace_common
  .size vb_trace_127,.-vb_trace_127
  .global vb_trace_128
  .type vb_trace_128,%function
  .thumb_func
vb_trace_128:
  movw ip,#128
  b.w vb_trace_common
  .size vb_trace_128,.-vb_trace_128
  .global vb_trace_129
  .type vb_trace_129,%function
  .thumb_func
vb_trace_129:
  movw ip,#129
  b.w vb_trace_common
  .size vb_trace_129,.-vb_trace_129
  .global vb_trace_130
  .type vb_trace_130,%function
  .thumb_func
vb_trace_130:
  movw ip,#130
  b.w vb_trace_common
  .size vb_trace_130,.-vb_trace_130
  .global vb_trace_131
  .type vb_trace_131,%function
  .thumb_func
vb_trace_131:
  movw ip,#131
  b.w vb_trace_common
  .size vb_trace_131,.-vb_trace_131
  .global vb_trace_132
  .type vb_trace_132,%function
  .thumb_func
vb_trace_132:
  movw ip,#132
  b.w vb_trace_common
  .size vb_trace_132,.-vb_trace_132
  .global vb_trace_133
  .type vb_trace_133,%function
  .thumb_func
vb_trace_133:
  movw ip,#133
  b.w vb_trace_common
  .size vb_trace_133,.-vb_trace_133
  .global vb_trace_134
  .type vb_trace_134,%function
  .thumb_func
vb_trace_134:
  movw ip,#134
  b.w vb_trace_common
  .size vb_trace_134,.-vb_trace_134
  .global vb_trace_135
  .type vb_trace_135,%function
  .thumb_func
vb_trace_135:
  movw ip,#135
  b.w vb_trace_common
  .size vb_trace_135,.-vb_trace_135
  .global vb_trace_136
  .type vb_trace_136,%function
  .thumb_func
vb_trace_136:
  movw ip,#136
  b.w vb_trace_common
  .size vb_trace_136,.-vb_trace_136
  .global vb_trace_137
  .type vb_trace_137,%function
  .thumb_func
vb_trace_137:
  movw ip,#137
  b.w vb_trace_common
  .size vb_trace_137,.-vb_trace_137
  .global vb_trace_138
  .type vb_trace_138,%function
  .thumb_func
vb_trace_138:
  movw ip,#138
  b.w vb_trace_common
  .size vb_trace_138,.-vb_trace_138
  .global vb_trace_139
  .type vb_trace_139,%function
  .thumb_func
vb_trace_139:
  movw ip,#139
  b.w vb_trace_common
  .size vb_trace_139,.-vb_trace_139
  .global vb_trace_140
  .type vb_trace_140,%function
  .thumb_func
vb_trace_140:
  movw ip,#140
  b.w vb_trace_common
  .size vb_trace_140,.-vb_trace_140
  .global vb_trace_141
  .type vb_trace_141,%function
  .thumb_func
vb_trace_141:
  movw ip,#141
  b.w vb_trace_common
  .size vb_trace_141,.-vb_trace_141
  .global vb_trace_142
  .type vb_trace_142,%function
  .thumb_func
vb_trace_142:
  movw ip,#142
  b.w vb_trace_common
  .size vb_trace_142,.-vb_trace_142
  .global vb_trace_143
  .type vb_trace_143,%function
  .thumb_func
vb_trace_143:
  movw ip,#143
  b.w vb_trace_common
  .size vb_trace_143,.-vb_trace_143
  .global vb_trace_144
  .type vb_trace_144,%function
  .thumb_func
vb_trace_144:
  movw ip,#144
  b.w vb_trace_common
  .size vb_trace_144,.-vb_trace_144
  .global vb_trace_145
  .type vb_trace_145,%function
  .thumb_func
vb_trace_145:
  movw ip,#145
  b.w vb_trace_common
  .size vb_trace_145,.-vb_trace_145
  .global vb_trace_146
  .type vb_trace_146,%function
  .thumb_func
vb_trace_146:
  movw ip,#146
  b.w vb_trace_common
  .size vb_trace_146,.-vb_trace_146
  .global vb_trace_147
  .type vb_trace_147,%function
  .thumb_func
vb_trace_147:
  movw ip,#147
  b.w vb_trace_common
  .size vb_trace_147,.-vb_trace_147
  .global vb_trace_148
  .type vb_trace_148,%function
  .thumb_func
vb_trace_148:
  movw ip,#148
  b.w vb_trace_common
  .size vb_trace_148,.-vb_trace_148
  .global vb_trace_149
  .type vb_trace_149,%function
  .thumb_func
vb_trace_149:
  movw ip,#149
  b.w vb_trace_common
  .size vb_trace_149,.-vb_trace_149
  .global vb_trace_150
  .type vb_trace_150,%function
  .thumb_func
vb_trace_150:
  movw ip,#150
  b.w vb_trace_common
  .size vb_trace_150,.-vb_trace_150
  .global vb_trace_151
  .type vb_trace_151,%function
  .thumb_func
vb_trace_151:
  movw ip,#151
  b.w vb_trace_common
  .size vb_trace_151,.-vb_trace_151
  .global vb_trace_152
  .type vb_trace_152,%function
  .thumb_func
vb_trace_152:
  movw ip,#152
  b.w vb_trace_common
  .size vb_trace_152,.-vb_trace_152
  .global vb_trace_153
  .type vb_trace_153,%function
  .thumb_func
vb_trace_153:
  movw ip,#153
  b.w vb_trace_common
  .size vb_trace_153,.-vb_trace_153
  .global vb_trace_154
  .type vb_trace_154,%function
  .thumb_func
vb_trace_154:
  movw ip,#154
  b.w vb_trace_common
  .size vb_trace_154,.-vb_trace_154
  .global vb_trace_155
  .type vb_trace_155,%function
  .thumb_func
vb_trace_155:
  movw ip,#155
  b.w vb_trace_common
  .size vb_trace_155,.-vb_trace_155
  .global vb_trace_156
  .type vb_trace_156,%function
  .thumb_func
vb_trace_156:
  movw ip,#156
  b.w vb_trace_common
  .size vb_trace_156,.-vb_trace_156
  .global vb_trace_157
  .type vb_trace_157,%function
  .thumb_func
vb_trace_157:
  movw ip,#157
  b.w vb_trace_common
  .size vb_trace_157,.-vb_trace_157
  .global vb_trace_158
  .type vb_trace_158,%function
  .thumb_func
vb_trace_158:
  movw ip,#158
  b.w vb_trace_common
  .size vb_trace_158,.-vb_trace_158
  .global vb_trace_159
  .type vb_trace_159,%function
  .thumb_func
vb_trace_159:
  movw ip,#159
  b.w vb_trace_common
  .size vb_trace_159,.-vb_trace_159
  .global vb_trace_160
  .type vb_trace_160,%function
  .thumb_func
vb_trace_160:
  movw ip,#160
  b.w vb_trace_common
  .size vb_trace_160,.-vb_trace_160
  .global vb_trace_161
  .type vb_trace_161,%function
  .thumb_func
vb_trace_161:
  movw ip,#161
  b.w vb_trace_common
  .size vb_trace_161,.-vb_trace_161
  .global vb_trace_162
  .type vb_trace_162,%function
  .thumb_func
vb_trace_162:
  movw ip,#162
  b.w vb_trace_common
  .size vb_trace_162,.-vb_trace_162
  .global vb_trace_163
  .type vb_trace_163,%function
  .thumb_func
vb_trace_163:
  movw ip,#163
  b.w vb_trace_common
  .size vb_trace_163,.-vb_trace_163
  .global vb_trace_164
  .type vb_trace_164,%function
  .thumb_func
vb_trace_164:
  movw ip,#164
  b.w vb_trace_common
  .size vb_trace_164,.-vb_trace_164
  .global vb_trace_165
  .type vb_trace_165,%function
  .thumb_func
vb_trace_165:
  movw ip,#165
  b.w vb_trace_common
  .size vb_trace_165,.-vb_trace_165
  .global vb_trace_166
  .type vb_trace_166,%function
  .thumb_func
vb_trace_166:
  movw ip,#166
  b.w vb_trace_common
  .size vb_trace_166,.-vb_trace_166
  .global vb_trace_167
  .type vb_trace_167,%function
  .thumb_func
vb_trace_167:
  movw ip,#167
  b.w vb_trace_common
  .size vb_trace_167,.-vb_trace_167
  .global vb_trace_168
  .type vb_trace_168,%function
  .thumb_func
vb_trace_168:
  movw ip,#168
  b.w vb_trace_common
  .size vb_trace_168,.-vb_trace_168
  .global vb_trace_169
  .type vb_trace_169,%function
  .thumb_func
vb_trace_169:
  movw ip,#169
  b.w vb_trace_common
  .size vb_trace_169,.-vb_trace_169
  .global vb_trace_170
  .type vb_trace_170,%function
  .thumb_func
vb_trace_170:
  movw ip,#170
  b.w vb_trace_common
  .size vb_trace_170,.-vb_trace_170
  .global vb_trace_171
  .type vb_trace_171,%function
  .thumb_func
vb_trace_171:
  movw ip,#171
  b.w vb_trace_common
  .size vb_trace_171,.-vb_trace_171
  .global vb_trace_172
  .type vb_trace_172,%function
  .thumb_func
vb_trace_172:
  movw ip,#172
  b.w vb_trace_common
  .size vb_trace_172,.-vb_trace_172
  .global vb_trace_173
  .type vb_trace_173,%function
  .thumb_func
vb_trace_173:
  movw ip,#173
  b.w vb_trace_common
  .size vb_trace_173,.-vb_trace_173
  .global vb_trace_174
  .type vb_trace_174,%function
  .thumb_func
vb_trace_174:
  movw ip,#174
  b.w vb_trace_common
  .size vb_trace_174,.-vb_trace_174
  .global vb_trace_175
  .type vb_trace_175,%function
  .thumb_func
vb_trace_175:
  movw ip,#175
  b.w vb_trace_common
  .size vb_trace_175,.-vb_trace_175
  .global vb_trace_176
  .type vb_trace_176,%function
  .thumb_func
vb_trace_176:
  movw ip,#176
  b.w vb_trace_common
  .size vb_trace_176,.-vb_trace_176
  .global vb_trace_177
  .type vb_trace_177,%function
  .thumb_func
vb_trace_177:
  movw ip,#177
  b.w vb_trace_common
  .size vb_trace_177,.-vb_trace_177
  .global vb_trace_178
  .type vb_trace_178,%function
  .thumb_func
vb_trace_178:
  movw ip,#178
  b.w vb_trace_common
  .size vb_trace_178,.-vb_trace_178
  .global vb_trace_179
  .type vb_trace_179,%function
  .thumb_func
vb_trace_179:
  movw ip,#179
  b.w vb_trace_common
  .size vb_trace_179,.-vb_trace_179
  .global vb_trace_180
  .type vb_trace_180,%function
  .thumb_func
vb_trace_180:
  movw ip,#180
  b.w vb_trace_common
  .size vb_trace_180,.-vb_trace_180
  .global vb_trace_181
  .type vb_trace_181,%function
  .thumb_func
vb_trace_181:
  movw ip,#181
  b.w vb_trace_common
  .size vb_trace_181,.-vb_trace_181
  .global vb_trace_182
  .type vb_trace_182,%function
  .thumb_func
vb_trace_182:
  movw ip,#182
  b.w vb_trace_common
  .size vb_trace_182,.-vb_trace_182
  .global vb_trace_183
  .type vb_trace_183,%function
  .thumb_func
vb_trace_183:
  movw ip,#183
  b.w vb_trace_common
  .size vb_trace_183,.-vb_trace_183
  .global vb_trace_184
  .type vb_trace_184,%function
  .thumb_func
vb_trace_184:
  movw ip,#184
  b.w vb_trace_common
  .size vb_trace_184,.-vb_trace_184
  .global vb_trace_185
  .type vb_trace_185,%function
  .thumb_func
vb_trace_185:
  movw ip,#185
  b.w vb_trace_common
  .size vb_trace_185,.-vb_trace_185
  .global vb_trace_186
  .type vb_trace_186,%function
  .thumb_func
vb_trace_186:
  movw ip,#186
  b.w vb_trace_common
  .size vb_trace_186,.-vb_trace_186
  .global vb_trace_187
  .type vb_trace_187,%function
  .thumb_func
vb_trace_187:
  movw ip,#187
  b.w vb_trace_common
  .size vb_trace_187,.-vb_trace_187
  .global vb_trace_188
  .type vb_trace_188,%function
  .thumb_func
vb_trace_188:
  movw ip,#188
  b.w vb_trace_common
  .size vb_trace_188,.-vb_trace_188
  .global vb_trace_189
  .type vb_trace_189,%function
  .thumb_func
vb_trace_189:
  movw ip,#189
  b.w vb_trace_common
  .size vb_trace_189,.-vb_trace_189
  .global vb_trace_190
  .type vb_trace_190,%function
  .thumb_func
vb_trace_190:
  movw ip,#190
  b.w vb_trace_common
  .size vb_trace_190,.-vb_trace_190
  .global vb_trace_191
  .type vb_trace_191,%function
  .thumb_func
vb_trace_191:
  movw ip,#191
  b.w vb_trace_common
  .size vb_trace_191,.-vb_trace_191
  .global vb_trace_192
  .type vb_trace_192,%function
  .thumb_func
vb_trace_192:
  movw ip,#192
  b.w vb_trace_common
  .size vb_trace_192,.-vb_trace_192
  .global vb_trace_193
  .type vb_trace_193,%function
  .thumb_func
vb_trace_193:
  movw ip,#193
  b.w vb_trace_common
  .size vb_trace_193,.-vb_trace_193
  .global vb_trace_194
  .type vb_trace_194,%function
  .thumb_func
vb_trace_194:
  movw ip,#194
  b.w vb_trace_common
  .size vb_trace_194,.-vb_trace_194
  .global vb_trace_195
  .type vb_trace_195,%function
  .thumb_func
vb_trace_195:
  movw ip,#195
  b.w vb_trace_common
  .size vb_trace_195,.-vb_trace_195
  .global vb_trace_196
  .type vb_trace_196,%function
  .thumb_func
vb_trace_196:
  movw ip,#196
  b.w vb_trace_common
  .size vb_trace_196,.-vb_trace_196
  .global vb_trace_197
  .type vb_trace_197,%function
  .thumb_func
vb_trace_197:
  movw ip,#197
  b.w vb_trace_common
  .size vb_trace_197,.-vb_trace_197
  .global vb_trace_198
  .type vb_trace_198,%function
  .thumb_func
vb_trace_198:
  movw ip,#198
  b.w vb_trace_common
  .size vb_trace_198,.-vb_trace_198
  .global vb_trace_199
  .type vb_trace_199,%function
  .thumb_func
vb_trace_199:
  movw ip,#199
  b.w vb_trace_common
  .size vb_trace_199,.-vb_trace_199
  .global vb_trace_200
  .type vb_trace_200,%function
  .thumb_func
vb_trace_200:
  movw ip,#200
  b.w vb_trace_common
  .size vb_trace_200,.-vb_trace_200
  .global vb_trace_201
  .type vb_trace_201,%function
  .thumb_func
vb_trace_201:
  movw ip,#201
  b.w vb_trace_common
  .size vb_trace_201,.-vb_trace_201
  .global vb_trace_202
  .type vb_trace_202,%function
  .thumb_func
vb_trace_202:
  movw ip,#202
  b.w vb_trace_common
  .size vb_trace_202,.-vb_trace_202
  .global vb_trace_203
  .type vb_trace_203,%function
  .thumb_func
vb_trace_203:
  movw ip,#203
  b.w vb_trace_common
  .size vb_trace_203,.-vb_trace_203
  .global vb_trace_204
  .type vb_trace_204,%function
  .thumb_func
vb_trace_204:
  movw ip,#204
  b.w vb_trace_common
  .size vb_trace_204,.-vb_trace_204
  .global vb_trace_205
  .type vb_trace_205,%function
  .thumb_func
vb_trace_205:
  movw ip,#205
  b.w vb_trace_common
  .size vb_trace_205,.-vb_trace_205
  .global vb_trace_206
  .type vb_trace_206,%function
  .thumb_func
vb_trace_206:
  movw ip,#206
  b.w vb_trace_common
  .size vb_trace_206,.-vb_trace_206
  .global vb_trace_207
  .type vb_trace_207,%function
  .thumb_func
vb_trace_207:
  movw ip,#207
  b.w vb_trace_common
  .size vb_trace_207,.-vb_trace_207
  .global vb_trace_208
  .type vb_trace_208,%function
  .thumb_func
vb_trace_208:
  movw ip,#208
  b.w vb_trace_common
  .size vb_trace_208,.-vb_trace_208
  .global vb_trace_209
  .type vb_trace_209,%function
  .thumb_func
vb_trace_209:
  movw ip,#209
  b.w vb_trace_common
  .size vb_trace_209,.-vb_trace_209
  .global vb_trace_210
  .type vb_trace_210,%function
  .thumb_func
vb_trace_210:
  movw ip,#210
  b.w vb_trace_common
  .size vb_trace_210,.-vb_trace_210
  .global vb_trace_211
  .type vb_trace_211,%function
  .thumb_func
vb_trace_211:
  movw ip,#211
  b.w vb_trace_common
  .size vb_trace_211,.-vb_trace_211
  .global vb_trace_212
  .type vb_trace_212,%function
  .thumb_func
vb_trace_212:
  movw ip,#212
  b.w vb_trace_common
  .size vb_trace_212,.-vb_trace_212
  .global vb_trace_213
  .type vb_trace_213,%function
  .thumb_func
vb_trace_213:
  movw ip,#213
  b.w vb_trace_common
  .size vb_trace_213,.-vb_trace_213
  .global vb_trace_214
  .type vb_trace_214,%function
  .thumb_func
vb_trace_214:
  movw ip,#214
  b.w vb_trace_common
  .size vb_trace_214,.-vb_trace_214
  .global vb_trace_215
  .type vb_trace_215,%function
  .thumb_func
vb_trace_215:
  movw ip,#215
  b.w vb_trace_common
  .size vb_trace_215,.-vb_trace_215
  .global vb_trace_216
  .type vb_trace_216,%function
  .thumb_func
vb_trace_216:
  movw ip,#216
  b.w vb_trace_common
  .size vb_trace_216,.-vb_trace_216
  .global vb_trace_217
  .type vb_trace_217,%function
  .thumb_func
vb_trace_217:
  movw ip,#217
  b.w vb_trace_common
  .size vb_trace_217,.-vb_trace_217
  .global vb_trace_218
  .type vb_trace_218,%function
  .thumb_func
vb_trace_218:
  movw ip,#218
  b.w vb_trace_common
  .size vb_trace_218,.-vb_trace_218
  .global vb_trace_219
  .type vb_trace_219,%function
  .thumb_func
vb_trace_219:
  movw ip,#219
  b.w vb_trace_common
  .size vb_trace_219,.-vb_trace_219
  .global vb_trace_220
  .type vb_trace_220,%function
  .thumb_func
vb_trace_220:
  movw ip,#220
  b.w vb_trace_common
  .size vb_trace_220,.-vb_trace_220
  .global vb_trace_221
  .type vb_trace_221,%function
  .thumb_func
vb_trace_221:
  movw ip,#221
  b.w vb_trace_common
  .size vb_trace_221,.-vb_trace_221
  .global vb_trace_222
  .type vb_trace_222,%function
  .thumb_func
vb_trace_222:
  movw ip,#222
  b.w vb_trace_common
  .size vb_trace_222,.-vb_trace_222
  .global vb_trace_223
  .type vb_trace_223,%function
  .thumb_func
vb_trace_223:
  movw ip,#223
  b.w vb_trace_common
  .size vb_trace_223,.-vb_trace_223
  .global vb_trace_224
  .type vb_trace_224,%function
  .thumb_func
vb_trace_224:
  movw ip,#224
  b.w vb_trace_common
  .size vb_trace_224,.-vb_trace_224
  .global vb_trace_225
  .type vb_trace_225,%function
  .thumb_func
vb_trace_225:
  movw ip,#225
  b.w vb_trace_common
  .size vb_trace_225,.-vb_trace_225
  .global vb_trace_226
  .type vb_trace_226,%function
  .thumb_func
vb_trace_226:
  movw ip,#226
  b.w vb_trace_common
  .size vb_trace_226,.-vb_trace_226
  .global vb_trace_227
  .type vb_trace_227,%function
  .thumb_func
vb_trace_227:
  movw ip,#227
  b.w vb_trace_common
  .size vb_trace_227,.-vb_trace_227
  .global vb_trace_228
  .type vb_trace_228,%function
  .thumb_func
vb_trace_228:
  movw ip,#228
  b.w vb_trace_common
  .size vb_trace_228,.-vb_trace_228
  .global vb_trace_229
  .type vb_trace_229,%function
  .thumb_func
vb_trace_229:
  movw ip,#229
  b.w vb_trace_common
  .size vb_trace_229,.-vb_trace_229
  .global vb_trace_230
  .type vb_trace_230,%function
  .thumb_func
vb_trace_230:
  movw ip,#230
  b.w vb_trace_common
  .size vb_trace_230,.-vb_trace_230
  .global vb_trace_231
  .type vb_trace_231,%function
  .thumb_func
vb_trace_231:
  movw ip,#231
  b.w vb_trace_common
  .size vb_trace_231,.-vb_trace_231
  .global vb_trace_232
  .type vb_trace_232,%function
  .thumb_func
vb_trace_232:
  movw ip,#232
  b.w vb_trace_common
  .size vb_trace_232,.-vb_trace_232
  .global vb_trace_233
  .type vb_trace_233,%function
  .thumb_func
vb_trace_233:
  movw ip,#233
  b.w vb_trace_common
  .size vb_trace_233,.-vb_trace_233
  .global vb_trace_234
  .type vb_trace_234,%function
  .thumb_func
vb_trace_234:
  movw ip,#234
  b.w vb_trace_common
  .size vb_trace_234,.-vb_trace_234
  .global vb_trace_235
  .type vb_trace_235,%function
  .thumb_func
vb_trace_235:
  movw ip,#235
  b.w vb_trace_common
  .size vb_trace_235,.-vb_trace_235
  .global vb_trace_236
  .type vb_trace_236,%function
  .thumb_func
vb_trace_236:
  movw ip,#236
  b.w vb_trace_common
  .size vb_trace_236,.-vb_trace_236
  .global vb_trace_237
  .type vb_trace_237,%function
  .thumb_func
vb_trace_237:
  movw ip,#237
  b.w vb_trace_common
  .size vb_trace_237,.-vb_trace_237
  .global vb_trace_238
  .type vb_trace_238,%function
  .thumb_func
vb_trace_238:
  movw ip,#238
  b.w vb_trace_common
  .size vb_trace_238,.-vb_trace_238
  .global vb_trace_239
  .type vb_trace_239,%function
  .thumb_func
vb_trace_239:
  movw ip,#239
  b.w vb_trace_common
  .size vb_trace_239,.-vb_trace_239
  .global vb_trace_240
  .type vb_trace_240,%function
  .thumb_func
vb_trace_240:
  movw ip,#240
  b.w vb_trace_common
  .size vb_trace_240,.-vb_trace_240
  .global vb_trace_241
  .type vb_trace_241,%function
  .thumb_func
vb_trace_241:
  movw ip,#241
  b.w vb_trace_common
  .size vb_trace_241,.-vb_trace_241
  .global vb_trace_242
  .type vb_trace_242,%function
  .thumb_func
vb_trace_242:
  movw ip,#242
  b.w vb_trace_common
  .size vb_trace_242,.-vb_trace_242
  .global vb_trace_243
  .type vb_trace_243,%function
  .thumb_func
vb_trace_243:
  movw ip,#243
  b.w vb_trace_common
  .size vb_trace_243,.-vb_trace_243
  .global vb_trace_244
  .type vb_trace_244,%function
  .thumb_func
vb_trace_244:
  movw ip,#244
  b.w vb_trace_common
  .size vb_trace_244,.-vb_trace_244
  .global vb_trace_245
  .type vb_trace_245,%function
  .thumb_func
vb_trace_245:
  movw ip,#245
  b.w vb_trace_common
  .size vb_trace_245,.-vb_trace_245
  .global vb_trace_246
  .type vb_trace_246,%function
  .thumb_func
vb_trace_246:
  movw ip,#246
  b.w vb_trace_common
  .size vb_trace_246,.-vb_trace_246
  .global vb_trace_247
  .type vb_trace_247,%function
  .thumb_func
vb_trace_247:
  movw ip,#247
  b.w vb_trace_common
  .size vb_trace_247,.-vb_trace_247
  .global vb_trace_248
  .type vb_trace_248,%function
  .thumb_func
vb_trace_248:
  movw ip,#248
  b.w vb_trace_common
  .size vb_trace_248,.-vb_trace_248
  .global vb_trace_249
  .type vb_trace_249,%function
  .thumb_func
vb_trace_249:
  movw ip,#249
  b.w vb_trace_common
  .size vb_trace_249,.-vb_trace_249
  .global vb_trace_250
  .type vb_trace_250,%function
  .thumb_func
vb_trace_250:
  movw ip,#250
  b.w vb_trace_common
  .size vb_trace_250,.-vb_trace_250
  .global vb_trace_251
  .type vb_trace_251,%function
  .thumb_func
vb_trace_251:
  movw ip,#251
  b.w vb_trace_common
  .size vb_trace_251,.-vb_trace_251
  .global vb_trace_252
  .type vb_trace_252,%function
  .thumb_func
vb_trace_252:
  movw ip,#252
  b.w vb_trace_common
  .size vb_trace_252,.-vb_trace_252
  .global vb_trace_253
  .type vb_trace_253,%function
  .thumb_func
vb_trace_253:
  movw ip,#253
  b.w vb_trace_common
  .size vb_trace_253,.-vb_trace_253
  .global vb_trace_254
  .type vb_trace_254,%function
  .thumb_func
vb_trace_254:
  movw ip,#254
  b.w vb_trace_common
  .size vb_trace_254,.-vb_trace_254
  .global vb_trace_255
  .type vb_trace_255,%function
  .thumb_func
vb_trace_255:
  movw ip,#255
  b.w vb_trace_common
  .size vb_trace_255,.-vb_trace_255
