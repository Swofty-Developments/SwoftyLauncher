mod apply;
mod car;
mod db_ops;
mod display;
mod erp;
mod field_names;
mod game_db;
mod hud;
mod pkg;
mod resolve;
mod stat_id_cache;
mod stat_ids;

#[cfg(test)]
mod tests;

pub use apply::add_row::add_row_name;
pub use apply::add_row::counts::copy_counts_off;
pub use apply::{
    AddedRow, DbReport, Rewrite, apply_db_op, apply_db_ops, apply_db_ops_lenient, apply_db_ops_report,
    row_keys,
};
pub use car::{
    Area, CarFinish, CarFrom, CarOp, CarSlot, WRITABLE_KINDS, hex_colour, is_car_archive,
    is_fom_copy_archive, writable,
};
pub use db_ops::{CopyMode, DbOp, DbOps, IdFrom, SideData, StatIdMode};
pub use display::{DisplayOp, MAX_ELEMENTS, PICTURE_HEIGHT, PICTURE_WIDTH};
pub use erp::{ErpOp, MaterialNumber, MaterialValue};
pub use field_names::{ANY_SHAPE, Claimed, FieldNames, RowIds, row_shape};
pub use hud::HudFile;
pub use pkg::{EventReplacement, PLACEMENT_SLOTS, PkgEdit, PkgPatch, PkgTarget, Signal};
pub use resolve::{Segment, Selector, first_segment, ids_exhausted, no_row, no_row_selectors, record_key};
pub use stat_ids::{
    MovedStatId, StatIdCeiling, TYRE_PRESET_TABLES, UNLOCK_FRESH_FROM, UNLOCK_KINDS, UNLOCK_ROW,
    UNLOCK_STAT_MAX, VIRTUAL_LISTS, explicit_stat_ids, is_unlock_ids, stat_id_ceiling,
    stat_id_ceiling_reason, stat_id_field, stat_id_unusable, unlock_list,
};
