CHECKS += check-spboot
#| the RG35XX SP's slot boot (`board/rg35xxsp/boot-slot.cmd`) run the way U-Boot runs it, the few
#| commands it uses stubbed over a made-up card: a whole slot loads and boots, a slot whose
#| `Image.lz4` is missing falls back to the other one with that slot's root and slot on the kernel's
#| line, and a card with neither slot boots nothing and says so
