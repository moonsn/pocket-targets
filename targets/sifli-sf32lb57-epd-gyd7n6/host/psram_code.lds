/* The JavaScript engine and the PocketJS runtime run from PSRAM, which fills a
 * cache line three to four times as fast as flash. main() copies them there
 * before it calls them.
 *
 * Added to the SDK's script. Instructions are fetched through the alias of the
 * PSRAM on the code bus, which also keeps the unwind tables in the flash within
 * reach. */
MEMORY
{
  PSRAM_CODE (rx) : ORIGIN = 0x10000000, LENGTH = 16M
}
SECTIONS
{
  .psram_code :
  {
    __psram_code_start__ = .;
    *qjs_*.o(.text .text.* .rodata .rodata.*)
    *pocket_guest_quickjs.o(.text .text.* .rodata .rodata.*)
    /* memcpy and its like run before the copy. */
    *libpocket_sifli_runtime.a:*(EXCLUDE_FILE(*:*compiler_builtins*) .text
                                 EXCLUDE_FILE(*:*compiler_builtins*) .text.*
                                 EXCLUDE_FILE(*:*compiler_builtins*) .rodata
                                 EXCLUDE_FILE(*:*compiler_builtins*) .rodata.*)
    . = ALIGN(32);
    __psram_code_end__ = .;
  } > PSRAM_CODE AT > ROM
  __psram_code_load__ = LOADADDR(.psram_code);
}
INSERT BEFORE .text;
SECTIONS
{
  /* The same memory on the data bus, ahead of everything else in it. */
  .psram_code_space (NOLOAD) :
  {
    __psram_code_space__ = .;
    . = . + SIZEOF(.psram_code);
  } > PSRAM
}
INSERT BEFORE .RW_PSRAM1;
ASSERT(__psram_code_space__ - ORIGIN(PSRAM) == __psram_code_start__ - ORIGIN(PSRAM_CODE),
       "the code is copied to where it runs")
