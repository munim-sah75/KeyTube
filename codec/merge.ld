SECTIONS {
 .text 0 : { *(.text .text.* .glue_7 .glue_7t .vfp11_veneer .v4_bx) }
 .rodata 0 : { *(.rodata .rodata.* .constdata) }
 .data 0 : { *(.data .data.*) }
 .bss 0 : { *(.bss .bss.* COMMON) }
 /DISCARD/ : { *(.comment .note* .ARM.* .debug* .eh_frame* .iplt .rel.iplt .igot*) }
}
