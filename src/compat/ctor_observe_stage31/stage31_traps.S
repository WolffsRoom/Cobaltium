/* Stage 31: named traps (generated). Each stub keeps the caller's r0-r3,
 * r7 (Thumb frame pointer) and lr untouched, puts its index in ip and jumps
 * to vb_trap_common, which saves {r0-r3,r7,lr} and calls
 * vb_trap_hit_regs(idx, regs). The handler never returns. */
  .syntax unified
  .eabi_attribute Tag_ABI_enum_size, 2
  .eabi_attribute Tag_ABI_VFP_args, 1
  .thumb
  .text
  .align 2
  .global vb_trap_common
  .type vb_trap_common,%function
  .thumb_func
vb_trap_common:
  push {r0-r3,r7,lr}
  mov r0,ip
  mov r1,sp
  bl vb_trap_hit_regs
  udf #0
  .size vb_trap_common,.-vb_trap_common
  .global vb_trap_0
  .type vb_trap_0,%function
  .thumb_func
vb_trap_0:
  movw ip,#0
  b.w vb_trap_common
  .size vb_trap_0,.-vb_trap_0
  .global vb_trap_1
  .type vb_trap_1,%function
  .thumb_func
vb_trap_1:
  movw ip,#1
  b.w vb_trap_common
  .size vb_trap_1,.-vb_trap_1
  .global vb_trap_2
  .type vb_trap_2,%function
  .thumb_func
vb_trap_2:
  movw ip,#2
  b.w vb_trap_common
  .size vb_trap_2,.-vb_trap_2
  .global vb_trap_3
  .type vb_trap_3,%function
  .thumb_func
vb_trap_3:
  movw ip,#3
  b.w vb_trap_common
  .size vb_trap_3,.-vb_trap_3
  .global vb_trap_4
  .type vb_trap_4,%function
  .thumb_func
vb_trap_4:
  movw ip,#4
  b.w vb_trap_common
  .size vb_trap_4,.-vb_trap_4
  .global vb_trap_5
  .type vb_trap_5,%function
  .thumb_func
vb_trap_5:
  movw ip,#5
  b.w vb_trap_common
  .size vb_trap_5,.-vb_trap_5
  .global vb_trap_6
  .type vb_trap_6,%function
  .thumb_func
vb_trap_6:
  movw ip,#6
  b.w vb_trap_common
  .size vb_trap_6,.-vb_trap_6
  .global vb_trap_7
  .type vb_trap_7,%function
  .thumb_func
vb_trap_7:
  movw ip,#7
  b.w vb_trap_common
  .size vb_trap_7,.-vb_trap_7
  .global vb_trap_8
  .type vb_trap_8,%function
  .thumb_func
vb_trap_8:
  movw ip,#8
  b.w vb_trap_common
  .size vb_trap_8,.-vb_trap_8
  .global vb_trap_9
  .type vb_trap_9,%function
  .thumb_func
vb_trap_9:
  movw ip,#9
  b.w vb_trap_common
  .size vb_trap_9,.-vb_trap_9
  .global vb_trap_10
  .type vb_trap_10,%function
  .thumb_func
vb_trap_10:
  movw ip,#10
  b.w vb_trap_common
  .size vb_trap_10,.-vb_trap_10
  .global vb_trap_11
  .type vb_trap_11,%function
  .thumb_func
vb_trap_11:
  movw ip,#11
  b.w vb_trap_common
  .size vb_trap_11,.-vb_trap_11
  .global vb_trap_12
  .type vb_trap_12,%function
  .thumb_func
vb_trap_12:
  movw ip,#12
  b.w vb_trap_common
  .size vb_trap_12,.-vb_trap_12
  .global vb_trap_13
  .type vb_trap_13,%function
  .thumb_func
vb_trap_13:
  movw ip,#13
  b.w vb_trap_common
  .size vb_trap_13,.-vb_trap_13
  .global vb_trap_14
  .type vb_trap_14,%function
  .thumb_func
vb_trap_14:
  movw ip,#14
  b.w vb_trap_common
  .size vb_trap_14,.-vb_trap_14
  .global vb_trap_15
  .type vb_trap_15,%function
  .thumb_func
vb_trap_15:
  movw ip,#15
  b.w vb_trap_common
  .size vb_trap_15,.-vb_trap_15
  .global vb_trap_16
  .type vb_trap_16,%function
  .thumb_func
vb_trap_16:
  movw ip,#16
  b.w vb_trap_common
  .size vb_trap_16,.-vb_trap_16
  .global vb_trap_17
  .type vb_trap_17,%function
  .thumb_func
vb_trap_17:
  movw ip,#17
  b.w vb_trap_common
  .size vb_trap_17,.-vb_trap_17
  .global vb_trap_18
  .type vb_trap_18,%function
  .thumb_func
vb_trap_18:
  movw ip,#18
  b.w vb_trap_common
  .size vb_trap_18,.-vb_trap_18
  .global vb_trap_19
  .type vb_trap_19,%function
  .thumb_func
vb_trap_19:
  movw ip,#19
  b.w vb_trap_common
  .size vb_trap_19,.-vb_trap_19
  .global vb_trap_20
  .type vb_trap_20,%function
  .thumb_func
vb_trap_20:
  movw ip,#20
  b.w vb_trap_common
  .size vb_trap_20,.-vb_trap_20
  .global vb_trap_21
  .type vb_trap_21,%function
  .thumb_func
vb_trap_21:
  movw ip,#21
  b.w vb_trap_common
  .size vb_trap_21,.-vb_trap_21
  .global vb_trap_22
  .type vb_trap_22,%function
  .thumb_func
vb_trap_22:
  movw ip,#22
  b.w vb_trap_common
  .size vb_trap_22,.-vb_trap_22
  .global vb_trap_23
  .type vb_trap_23,%function
  .thumb_func
vb_trap_23:
  movw ip,#23
  b.w vb_trap_common
  .size vb_trap_23,.-vb_trap_23
  .global vb_trap_24
  .type vb_trap_24,%function
  .thumb_func
vb_trap_24:
  movw ip,#24
  b.w vb_trap_common
  .size vb_trap_24,.-vb_trap_24
  .global vb_trap_25
  .type vb_trap_25,%function
  .thumb_func
vb_trap_25:
  movw ip,#25
  b.w vb_trap_common
  .size vb_trap_25,.-vb_trap_25
  .global vb_trap_26
  .type vb_trap_26,%function
  .thumb_func
vb_trap_26:
  movw ip,#26
  b.w vb_trap_common
  .size vb_trap_26,.-vb_trap_26
  .global vb_trap_27
  .type vb_trap_27,%function
  .thumb_func
vb_trap_27:
  movw ip,#27
  b.w vb_trap_common
  .size vb_trap_27,.-vb_trap_27
  .global vb_trap_28
  .type vb_trap_28,%function
  .thumb_func
vb_trap_28:
  movw ip,#28
  b.w vb_trap_common
  .size vb_trap_28,.-vb_trap_28
  .global vb_trap_29
  .type vb_trap_29,%function
  .thumb_func
vb_trap_29:
  movw ip,#29
  b.w vb_trap_common
  .size vb_trap_29,.-vb_trap_29
  .global vb_trap_30
  .type vb_trap_30,%function
  .thumb_func
vb_trap_30:
  movw ip,#30
  b.w vb_trap_common
  .size vb_trap_30,.-vb_trap_30
  .global vb_trap_31
  .type vb_trap_31,%function
  .thumb_func
vb_trap_31:
  movw ip,#31
  b.w vb_trap_common
  .size vb_trap_31,.-vb_trap_31
  .global vb_trap_32
  .type vb_trap_32,%function
  .thumb_func
vb_trap_32:
  movw ip,#32
  b.w vb_trap_common
  .size vb_trap_32,.-vb_trap_32
  .global vb_trap_33
  .type vb_trap_33,%function
  .thumb_func
vb_trap_33:
  movw ip,#33
  b.w vb_trap_common
  .size vb_trap_33,.-vb_trap_33
  .global vb_trap_34
  .type vb_trap_34,%function
  .thumb_func
vb_trap_34:
  movw ip,#34
  b.w vb_trap_common
  .size vb_trap_34,.-vb_trap_34
  .global vb_trap_35
  .type vb_trap_35,%function
  .thumb_func
vb_trap_35:
  movw ip,#35
  b.w vb_trap_common
  .size vb_trap_35,.-vb_trap_35
  .global vb_trap_36
  .type vb_trap_36,%function
  .thumb_func
vb_trap_36:
  movw ip,#36
  b.w vb_trap_common
  .size vb_trap_36,.-vb_trap_36
  .global vb_trap_37
  .type vb_trap_37,%function
  .thumb_func
vb_trap_37:
  movw ip,#37
  b.w vb_trap_common
  .size vb_trap_37,.-vb_trap_37
  .global vb_trap_38
  .type vb_trap_38,%function
  .thumb_func
vb_trap_38:
  movw ip,#38
  b.w vb_trap_common
  .size vb_trap_38,.-vb_trap_38
  .global vb_trap_39
  .type vb_trap_39,%function
  .thumb_func
vb_trap_39:
  movw ip,#39
  b.w vb_trap_common
  .size vb_trap_39,.-vb_trap_39
  .global vb_trap_40
  .type vb_trap_40,%function
  .thumb_func
vb_trap_40:
  movw ip,#40
  b.w vb_trap_common
  .size vb_trap_40,.-vb_trap_40
  .global vb_trap_41
  .type vb_trap_41,%function
  .thumb_func
vb_trap_41:
  movw ip,#41
  b.w vb_trap_common
  .size vb_trap_41,.-vb_trap_41
  .global vb_trap_42
  .type vb_trap_42,%function
  .thumb_func
vb_trap_42:
  movw ip,#42
  b.w vb_trap_common
  .size vb_trap_42,.-vb_trap_42
  .global vb_trap_43
  .type vb_trap_43,%function
  .thumb_func
vb_trap_43:
  movw ip,#43
  b.w vb_trap_common
  .size vb_trap_43,.-vb_trap_43
  .global vb_trap_44
  .type vb_trap_44,%function
  .thumb_func
vb_trap_44:
  movw ip,#44
  b.w vb_trap_common
  .size vb_trap_44,.-vb_trap_44
  .global vb_trap_45
  .type vb_trap_45,%function
  .thumb_func
vb_trap_45:
  movw ip,#45
  b.w vb_trap_common
  .size vb_trap_45,.-vb_trap_45
  .global vb_trap_46
  .type vb_trap_46,%function
  .thumb_func
vb_trap_46:
  movw ip,#46
  b.w vb_trap_common
  .size vb_trap_46,.-vb_trap_46
  .global vb_trap_47
  .type vb_trap_47,%function
  .thumb_func
vb_trap_47:
  movw ip,#47
  b.w vb_trap_common
  .size vb_trap_47,.-vb_trap_47
  .global vb_trap_48
  .type vb_trap_48,%function
  .thumb_func
vb_trap_48:
  movw ip,#48
  b.w vb_trap_common
  .size vb_trap_48,.-vb_trap_48
  .global vb_trap_49
  .type vb_trap_49,%function
  .thumb_func
vb_trap_49:
  movw ip,#49
  b.w vb_trap_common
  .size vb_trap_49,.-vb_trap_49
  .global vb_trap_50
  .type vb_trap_50,%function
  .thumb_func
vb_trap_50:
  movw ip,#50
  b.w vb_trap_common
  .size vb_trap_50,.-vb_trap_50
  .global vb_trap_51
  .type vb_trap_51,%function
  .thumb_func
vb_trap_51:
  movw ip,#51
  b.w vb_trap_common
  .size vb_trap_51,.-vb_trap_51
  .global vb_trap_52
  .type vb_trap_52,%function
  .thumb_func
vb_trap_52:
  movw ip,#52
  b.w vb_trap_common
  .size vb_trap_52,.-vb_trap_52
  .global vb_trap_53
  .type vb_trap_53,%function
  .thumb_func
vb_trap_53:
  movw ip,#53
  b.w vb_trap_common
  .size vb_trap_53,.-vb_trap_53
  .global vb_trap_54
  .type vb_trap_54,%function
  .thumb_func
vb_trap_54:
  movw ip,#54
  b.w vb_trap_common
  .size vb_trap_54,.-vb_trap_54
  .global vb_trap_55
  .type vb_trap_55,%function
  .thumb_func
vb_trap_55:
  movw ip,#55
  b.w vb_trap_common
  .size vb_trap_55,.-vb_trap_55
  .global vb_trap_56
  .type vb_trap_56,%function
  .thumb_func
vb_trap_56:
  movw ip,#56
  b.w vb_trap_common
  .size vb_trap_56,.-vb_trap_56
  .global vb_trap_57
  .type vb_trap_57,%function
  .thumb_func
vb_trap_57:
  movw ip,#57
  b.w vb_trap_common
  .size vb_trap_57,.-vb_trap_57
  .global vb_trap_58
  .type vb_trap_58,%function
  .thumb_func
vb_trap_58:
  movw ip,#58
  b.w vb_trap_common
  .size vb_trap_58,.-vb_trap_58
  .global vb_trap_59
  .type vb_trap_59,%function
  .thumb_func
vb_trap_59:
  movw ip,#59
  b.w vb_trap_common
  .size vb_trap_59,.-vb_trap_59
  .global vb_trap_60
  .type vb_trap_60,%function
  .thumb_func
vb_trap_60:
  movw ip,#60
  b.w vb_trap_common
  .size vb_trap_60,.-vb_trap_60
  .global vb_trap_61
  .type vb_trap_61,%function
  .thumb_func
vb_trap_61:
  movw ip,#61
  b.w vb_trap_common
  .size vb_trap_61,.-vb_trap_61
  .global vb_trap_62
  .type vb_trap_62,%function
  .thumb_func
vb_trap_62:
  movw ip,#62
  b.w vb_trap_common
  .size vb_trap_62,.-vb_trap_62
  .global vb_trap_63
  .type vb_trap_63,%function
  .thumb_func
vb_trap_63:
  movw ip,#63
  b.w vb_trap_common
  .size vb_trap_63,.-vb_trap_63
  .global vb_trap_64
  .type vb_trap_64,%function
  .thumb_func
vb_trap_64:
  movw ip,#64
  b.w vb_trap_common
  .size vb_trap_64,.-vb_trap_64
  .global vb_trap_65
  .type vb_trap_65,%function
  .thumb_func
vb_trap_65:
  movw ip,#65
  b.w vb_trap_common
  .size vb_trap_65,.-vb_trap_65
  .global vb_trap_66
  .type vb_trap_66,%function
  .thumb_func
vb_trap_66:
  movw ip,#66
  b.w vb_trap_common
  .size vb_trap_66,.-vb_trap_66
  .global vb_trap_67
  .type vb_trap_67,%function
  .thumb_func
vb_trap_67:
  movw ip,#67
  b.w vb_trap_common
  .size vb_trap_67,.-vb_trap_67
  .global vb_trap_68
  .type vb_trap_68,%function
  .thumb_func
vb_trap_68:
  movw ip,#68
  b.w vb_trap_common
  .size vb_trap_68,.-vb_trap_68
  .global vb_trap_69
  .type vb_trap_69,%function
  .thumb_func
vb_trap_69:
  movw ip,#69
  b.w vb_trap_common
  .size vb_trap_69,.-vb_trap_69
  .global vb_trap_70
  .type vb_trap_70,%function
  .thumb_func
vb_trap_70:
  movw ip,#70
  b.w vb_trap_common
  .size vb_trap_70,.-vb_trap_70
  .global vb_trap_71
  .type vb_trap_71,%function
  .thumb_func
vb_trap_71:
  movw ip,#71
  b.w vb_trap_common
  .size vb_trap_71,.-vb_trap_71
  .global vb_trap_72
  .type vb_trap_72,%function
  .thumb_func
vb_trap_72:
  movw ip,#72
  b.w vb_trap_common
  .size vb_trap_72,.-vb_trap_72
  .global vb_trap_73
  .type vb_trap_73,%function
  .thumb_func
vb_trap_73:
  movw ip,#73
  b.w vb_trap_common
  .size vb_trap_73,.-vb_trap_73
  .global vb_trap_74
  .type vb_trap_74,%function
  .thumb_func
vb_trap_74:
  movw ip,#74
  b.w vb_trap_common
  .size vb_trap_74,.-vb_trap_74
  .global vb_trap_75
  .type vb_trap_75,%function
  .thumb_func
vb_trap_75:
  movw ip,#75
  b.w vb_trap_common
  .size vb_trap_75,.-vb_trap_75
  .global vb_trap_76
  .type vb_trap_76,%function
  .thumb_func
vb_trap_76:
  movw ip,#76
  b.w vb_trap_common
  .size vb_trap_76,.-vb_trap_76
  .global vb_trap_77
  .type vb_trap_77,%function
  .thumb_func
vb_trap_77:
  movw ip,#77
  b.w vb_trap_common
  .size vb_trap_77,.-vb_trap_77
  .global vb_trap_78
  .type vb_trap_78,%function
  .thumb_func
vb_trap_78:
  movw ip,#78
  b.w vb_trap_common
  .size vb_trap_78,.-vb_trap_78
  .global vb_trap_79
  .type vb_trap_79,%function
  .thumb_func
vb_trap_79:
  movw ip,#79
  b.w vb_trap_common
  .size vb_trap_79,.-vb_trap_79
  .global vb_trap_80
  .type vb_trap_80,%function
  .thumb_func
vb_trap_80:
  movw ip,#80
  b.w vb_trap_common
  .size vb_trap_80,.-vb_trap_80
  .global vb_trap_81
  .type vb_trap_81,%function
  .thumb_func
vb_trap_81:
  movw ip,#81
  b.w vb_trap_common
  .size vb_trap_81,.-vb_trap_81
  .global vb_trap_82
  .type vb_trap_82,%function
  .thumb_func
vb_trap_82:
  movw ip,#82
  b.w vb_trap_common
  .size vb_trap_82,.-vb_trap_82
  .global vb_trap_83
  .type vb_trap_83,%function
  .thumb_func
vb_trap_83:
  movw ip,#83
  b.w vb_trap_common
  .size vb_trap_83,.-vb_trap_83
  .global vb_trap_84
  .type vb_trap_84,%function
  .thumb_func
vb_trap_84:
  movw ip,#84
  b.w vb_trap_common
  .size vb_trap_84,.-vb_trap_84
  .global vb_trap_85
  .type vb_trap_85,%function
  .thumb_func
vb_trap_85:
  movw ip,#85
  b.w vb_trap_common
  .size vb_trap_85,.-vb_trap_85
  .global vb_trap_86
  .type vb_trap_86,%function
  .thumb_func
vb_trap_86:
  movw ip,#86
  b.w vb_trap_common
  .size vb_trap_86,.-vb_trap_86
  .global vb_trap_87
  .type vb_trap_87,%function
  .thumb_func
vb_trap_87:
  movw ip,#87
  b.w vb_trap_common
  .size vb_trap_87,.-vb_trap_87
  .global vb_trap_88
  .type vb_trap_88,%function
  .thumb_func
vb_trap_88:
  movw ip,#88
  b.w vb_trap_common
  .size vb_trap_88,.-vb_trap_88
  .global vb_trap_89
  .type vb_trap_89,%function
  .thumb_func
vb_trap_89:
  movw ip,#89
  b.w vb_trap_common
  .size vb_trap_89,.-vb_trap_89
  .global vb_trap_90
  .type vb_trap_90,%function
  .thumb_func
vb_trap_90:
  movw ip,#90
  b.w vb_trap_common
  .size vb_trap_90,.-vb_trap_90
  .global vb_trap_91
  .type vb_trap_91,%function
  .thumb_func
vb_trap_91:
  movw ip,#91
  b.w vb_trap_common
  .size vb_trap_91,.-vb_trap_91
  .global vb_trap_92
  .type vb_trap_92,%function
  .thumb_func
vb_trap_92:
  movw ip,#92
  b.w vb_trap_common
  .size vb_trap_92,.-vb_trap_92
  .global vb_trap_93
  .type vb_trap_93,%function
  .thumb_func
vb_trap_93:
  movw ip,#93
  b.w vb_trap_common
  .size vb_trap_93,.-vb_trap_93
  .global vb_trap_94
  .type vb_trap_94,%function
  .thumb_func
vb_trap_94:
  movw ip,#94
  b.w vb_trap_common
  .size vb_trap_94,.-vb_trap_94
  .global vb_trap_95
  .type vb_trap_95,%function
  .thumb_func
vb_trap_95:
  movw ip,#95
  b.w vb_trap_common
  .size vb_trap_95,.-vb_trap_95
  .global vb_trap_96
  .type vb_trap_96,%function
  .thumb_func
vb_trap_96:
  movw ip,#96
  b.w vb_trap_common
  .size vb_trap_96,.-vb_trap_96
  .global vb_trap_97
  .type vb_trap_97,%function
  .thumb_func
vb_trap_97:
  movw ip,#97
  b.w vb_trap_common
  .size vb_trap_97,.-vb_trap_97
  .global vb_trap_98
  .type vb_trap_98,%function
  .thumb_func
vb_trap_98:
  movw ip,#98
  b.w vb_trap_common
  .size vb_trap_98,.-vb_trap_98
  .global vb_trap_99
  .type vb_trap_99,%function
  .thumb_func
vb_trap_99:
  movw ip,#99
  b.w vb_trap_common
  .size vb_trap_99,.-vb_trap_99
  .global vb_trap_100
  .type vb_trap_100,%function
  .thumb_func
vb_trap_100:
  movw ip,#100
  b.w vb_trap_common
  .size vb_trap_100,.-vb_trap_100
  .global vb_trap_101
  .type vb_trap_101,%function
  .thumb_func
vb_trap_101:
  movw ip,#101
  b.w vb_trap_common
  .size vb_trap_101,.-vb_trap_101
  .global vb_trap_102
  .type vb_trap_102,%function
  .thumb_func
vb_trap_102:
  movw ip,#102
  b.w vb_trap_common
  .size vb_trap_102,.-vb_trap_102
  .global vb_trap_103
  .type vb_trap_103,%function
  .thumb_func
vb_trap_103:
  movw ip,#103
  b.w vb_trap_common
  .size vb_trap_103,.-vb_trap_103
  .global vb_trap_104
  .type vb_trap_104,%function
  .thumb_func
vb_trap_104:
  movw ip,#104
  b.w vb_trap_common
  .size vb_trap_104,.-vb_trap_104
  .global vb_trap_105
  .type vb_trap_105,%function
  .thumb_func
vb_trap_105:
  movw ip,#105
  b.w vb_trap_common
  .size vb_trap_105,.-vb_trap_105
  .global vb_trap_106
  .type vb_trap_106,%function
  .thumb_func
vb_trap_106:
  movw ip,#106
  b.w vb_trap_common
  .size vb_trap_106,.-vb_trap_106
  .global vb_trap_107
  .type vb_trap_107,%function
  .thumb_func
vb_trap_107:
  movw ip,#107
  b.w vb_trap_common
  .size vb_trap_107,.-vb_trap_107
  .global vb_trap_108
  .type vb_trap_108,%function
  .thumb_func
vb_trap_108:
  movw ip,#108
  b.w vb_trap_common
  .size vb_trap_108,.-vb_trap_108
  .global vb_trap_109
  .type vb_trap_109,%function
  .thumb_func
vb_trap_109:
  movw ip,#109
  b.w vb_trap_common
  .size vb_trap_109,.-vb_trap_109
  .global vb_trap_110
  .type vb_trap_110,%function
  .thumb_func
vb_trap_110:
  movw ip,#110
  b.w vb_trap_common
  .size vb_trap_110,.-vb_trap_110
  .global vb_trap_111
  .type vb_trap_111,%function
  .thumb_func
vb_trap_111:
  movw ip,#111
  b.w vb_trap_common
  .size vb_trap_111,.-vb_trap_111
  .global vb_trap_112
  .type vb_trap_112,%function
  .thumb_func
vb_trap_112:
  movw ip,#112
  b.w vb_trap_common
  .size vb_trap_112,.-vb_trap_112
  .global vb_trap_113
  .type vb_trap_113,%function
  .thumb_func
vb_trap_113:
  movw ip,#113
  b.w vb_trap_common
  .size vb_trap_113,.-vb_trap_113
  .global vb_trap_114
  .type vb_trap_114,%function
  .thumb_func
vb_trap_114:
  movw ip,#114
  b.w vb_trap_common
  .size vb_trap_114,.-vb_trap_114
  .global vb_trap_115
  .type vb_trap_115,%function
  .thumb_func
vb_trap_115:
  movw ip,#115
  b.w vb_trap_common
  .size vb_trap_115,.-vb_trap_115
  .global vb_trap_116
  .type vb_trap_116,%function
  .thumb_func
vb_trap_116:
  movw ip,#116
  b.w vb_trap_common
  .size vb_trap_116,.-vb_trap_116
  .global vb_trap_117
  .type vb_trap_117,%function
  .thumb_func
vb_trap_117:
  movw ip,#117
  b.w vb_trap_common
  .size vb_trap_117,.-vb_trap_117
  .global vb_trap_118
  .type vb_trap_118,%function
  .thumb_func
vb_trap_118:
  movw ip,#118
  b.w vb_trap_common
  .size vb_trap_118,.-vb_trap_118
  .global vb_trap_119
  .type vb_trap_119,%function
  .thumb_func
vb_trap_119:
  movw ip,#119
  b.w vb_trap_common
  .size vb_trap_119,.-vb_trap_119
  .global vb_trap_120
  .type vb_trap_120,%function
  .thumb_func
vb_trap_120:
  movw ip,#120
  b.w vb_trap_common
  .size vb_trap_120,.-vb_trap_120
  .global vb_trap_121
  .type vb_trap_121,%function
  .thumb_func
vb_trap_121:
  movw ip,#121
  b.w vb_trap_common
  .size vb_trap_121,.-vb_trap_121
  .global vb_trap_122
  .type vb_trap_122,%function
  .thumb_func
vb_trap_122:
  movw ip,#122
  b.w vb_trap_common
  .size vb_trap_122,.-vb_trap_122
  .global vb_trap_123
  .type vb_trap_123,%function
  .thumb_func
vb_trap_123:
  movw ip,#123
  b.w vb_trap_common
  .size vb_trap_123,.-vb_trap_123
  .global vb_trap_124
  .type vb_trap_124,%function
  .thumb_func
vb_trap_124:
  movw ip,#124
  b.w vb_trap_common
  .size vb_trap_124,.-vb_trap_124
  .global vb_trap_125
  .type vb_trap_125,%function
  .thumb_func
vb_trap_125:
  movw ip,#125
  b.w vb_trap_common
  .size vb_trap_125,.-vb_trap_125
  .global vb_trap_126
  .type vb_trap_126,%function
  .thumb_func
vb_trap_126:
  movw ip,#126
  b.w vb_trap_common
  .size vb_trap_126,.-vb_trap_126
  .global vb_trap_127
  .type vb_trap_127,%function
  .thumb_func
vb_trap_127:
  movw ip,#127
  b.w vb_trap_common
  .size vb_trap_127,.-vb_trap_127
