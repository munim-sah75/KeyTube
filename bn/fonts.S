/* Noto Sans Bengali (SIL Open Font License 1.1), Bangla letters only */
    .section .rodata
    .global ktbn_regular
    .global ktbn_regular_end
    .global ktbn_bold
    .global ktbn_bold_end
    .balign 4
ktbn_regular:
    .incbin "regular.ttf"
ktbn_regular_end:
    .balign 4
ktbn_bold:
    .incbin "bold.ttf"
ktbn_bold_end:
