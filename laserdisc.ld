/* laserdisc.ld : script de lien du core laserdisc.
 * = sdk/ld/core_ram_emu.ld + un segment ITCM pour le code chaud (z80, 6502, sons).
 * Si l'edition de liens echoue, retirer la ligne CORE_LDSCRIPT du Makefile. */
INCLUDE gnw_ram_emu.ld
INCLUDE gnw_itcm_core.ld

MEMORY
{
  /* (xrw) matches reality: the image executes from writable AXI SRAM. */
  RAM_EMU (xrw) : ORIGIN = __RAM_EMU_START__, LENGTH = __RAM_EMU_LENGTH__
  ITCM    (xrw) : ORIGIN = __ITCM_CORE_START__, LENGTH = __ITCM_CORE_LENGTH__
}

PHDRS
{
  text PT_LOAD FLAGS(5); /* PF_R | PF_X */
  data PT_LOAD FLAGS(6); /* PF_R | PF_W */
  itcm PT_LOAD FLAGS(7);
}

SECTIONS
{
  /* ------------------------------------------------------------------ */
  /* Segment 0 payload (file-backed): entry + text/rodata + init_array  */
  /* ------------------------------------------------------------------ */
  /* ------------------------------------------------------------------ */
  /* ITCM (64 Ko, memoire la plus rapide) : processeurs emules + sons.   */
  /* Libere autant de RAM_EMU pour le tas (jeux Singe, cartes a ROM).    */
  /* Doit preceder .core_entry pour que ces .text n'y soient pas pris.   */
  /* ------------------------------------------------------------------ */
  .core_itcm __ITCM_CORE_START__ :
  {
    *rom_lair.o(.text*)
    *psg.o(.text*)
    /* code des jeux a ROM uniquement : rendu comme memoire aux jeux Singe (arena_reclaim, main.c) */
    . = ALIGN(32);
    __RECLAIM_ITCM_START__ = .;
    *z80.o(.text*)
    *m6502.o(.text*)
    *i86.o(.text*)
    *m6809.o(.text*)
    *rom_boards.o(.text.ffhot)    /* Firefox : acces memoire et dessin */
    . = ALIGN(32);
    __RECLAIM_ITCM_END__ = .;
    *lvm.o(.text*)                /* machine virtuelle Lua (jeux Singe) */
    . = ALIGN(4);
  } >ITCM :itcm
  __CORE_ITCM_CODE_END__ = .;
  __CORE_ITCM_BSS_END__ = .;
  ASSERT(__CORE_ITCM_BSS_END__ <= __ITCM_CORE_START__ + __ITCM_CORE_LENGTH__, "Error: ITCM overflow")

  .core_entry __RAM_EMU_START__ :
  {
    /* Offset 0: Thumb trampoline — firmware jumps here blindly. */
    KEEP(*(.core_entry))

    /* ABI bake-ins for pack_core.py (KEEP: otherwise --gc-sections drops). */
    KEEP(*(.gw_core_bridge_probe))

    . = ALIGN(32);
    __RECLAIM_RAM_START__ = .;
    *m68k.o(.text* .rodata*)
    . = ALIGN(32);
    __CUBEQ_CODE_START__ = .;       /* copie en ITCM au lancement de Cube Quest (cubeqst.c) : code relatif, sans appel externe */
    *cubeq.o(.text* .rodata*)
    __CUBEQ_CODE_END__ = .;
    *cubeqst.o(.text* .rodata*)
    *ssi263.o(.text* .rodata*)
    *tms5220.o(.text* .rodata*)
    *tqvoice.o(.text* .rodata*)
    . = ALIGN(32);
    __RECLAIM_RAM_END__ = .;
    *(.text*)
    *(.rodata*)
    *(.glue_7)
    *(.glue_7t)

    /* Nested in .core_entry so packaging needs no third --only-section. */
    . = ALIGN(4);
    __CORE_INIT_ARRAY_START__ = .;
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array*))
    __CORE_INIT_ARRAY_END__ = .;
  } >RAM_EMU :text

  /* ------------------------------------------------------------------ */
  /* Initialized data (file-backed). May be empty — do not ALIGN before. */
  /* ------------------------------------------------------------------ */
  .data :
  {
    *(.data*)
  } >RAM_EMU :data

  /* End of bytes stored in the CORE .bin for segment 0. */
  __CORE_CODE_END__ = .;

  /* ------------------------------------------------------------------ */
  /* BSS (NOT in the .bin). Firmware zeroes [__CORE_CODE_END__, here).  */
  /* ------------------------------------------------------------------ */
  .bss (NOLOAD) :
  {
    . = ALIGN(8);
    *(.bss*)
    *(COMMON)
    . = ALIGN(8);
  } >RAM_EMU :data

  __CORE_BSS_END__ = .;

  ASSERT(__CORE_BSS_END__ <= __RAM_EMU_END__,
         "Error: core code+data+bss overflows RAM_EMU")

  /* Empty unwind table bounds (Stella / -lstdc++ may still reference). */
  __exidx_start = .;
  __exidx_end = .;

  /DISCARD/ :
  {
    *(.fini_array*)
    *(.preinit_array*)
    *(.ARM.exidx*)
    *(.ARM.extab*)
    *(.comment)
    *(.ARM.attributes)
  }
}
