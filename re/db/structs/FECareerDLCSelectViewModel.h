// struct: FECareerDLCSelectViewModel
// subsystem: game
// size: 0x3b0  L2 decomp:re/decomp/141649f80.c (the screen factory's alloc size)
// notes: game::FECareerDLCSelectViewModel, the fe_career_dlc_select screen (vtable vt_Game_CareerDLCSelectViewModel 0x145738430; Game_FECareerDLCSelectViewModel_OnCommandRaised is slot 10)
struct FECareerDLCSelectViewModel {
    /* 0x390 */ uint32_t focused_id_hash; // L2 decomp:own objdump disasm 0x14bccf4f0-0x14bccf74e;xref:0x14bccf571,0x14bccf652 focus_changed (0x70d928ee) stores the selected item's id hash (u32 at [item+0x10], 0x1505 when the id is null) and back_pressed stores 0; on Steam build 26566308 the same body is at 0x14b989480 and the focus store at 0x14b9895e3; the core reads it to scroll the Addons row and needs an independent agree row
};
