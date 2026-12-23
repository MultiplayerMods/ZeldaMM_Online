OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(mm_bootstrap)
original_init = 0x00100024;
MEMORY {
    cave (rx) : ORIGIN = 0x0061cd8c, LENGTH = 0x274
    payload (rx) : ORIGIN = 0x007cf000, LENGTH = 0x11000
    menus (rx) : ORIGIN = 0x007e1000, LENGTH = 0x1c000
    font (r) : ORIGIN = 0x00ae0000, LENGTH = 0x70000
}
SECTIONS {
    .bootstrap : { KEEP(*(.text.bootstrap)) KEEP(*(.text.bootstrap.*)) } > cave
    .font : { KEEP(*(.rodata.nameplate)) } > font
    .menus : {
        *title_connection.o(.text* .rodata*) *notebook_connection.o(.text* .rodata*)
        *quest_connection.o(.text* .rodata*) *menu_layout.o(.text* .rodata*) KEEP(*item_buttons.o(.text* .rodata*))
        *connection.o(.text* .rodata*) *transport.o(.text* .rodata*) *native.o(.text* .rodata*)
        *link.o(.text* .rodata*) *link_thread.o(.text* .rodata*)
        *storage.o(.text* .rodata*) *settings.o(.text* .rodata*) *nickname.o(.text* .rodata*)
        *libctru.a:*(.text* .rodata*) *libc.a:*(.text* .rodata*) *libgcc.a:*(.text* .rodata*)
    } > menus
    .text : { KEEP(*(.text.hooks)) *(.text*) *(.rodata*) } > payload
    .data : { *(.data*) } > payload
    .bss (NOLOAD) : { *(.bss*) *(COMMON) } > payload
    /DISCARD/ : { *(.comment) *(.ARM.attributes) *(.ARM.exidx*) *(.ARM.extab*) }
    ASSERT(SIZEOF(.data)==0,"No initialized writable globals in payload")
    ASSERT(SIZEOF(.bss)==0,"Use reserved, explicitly initialized MMVisualState")
}
