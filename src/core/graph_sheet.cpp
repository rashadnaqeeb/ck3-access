#include "core/graph_sheet.h"

#include <algorithm>
#include <format>

#include "core/controls.h"
#include "core/loc.h"

namespace ck3::core {
namespace {
bool blank(const std::string& s) {
  return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; });
}
}  // namespace

GraphSheet& GraphSheet::region(const std::string& label, std::vector<std::string> columns, const std::string& role) {
  close_region();
  region_index_++;
  b_.set_region(Key(key_ + "reg:" + std::to_string(region_index_)));
  if (!label.empty()) {
    b_.push_context(label, !role.empty() ? role : !columns.empty() ? loc::text("role.table") : std::string(), false);
    context_open_ = true;
  }
  columns_ = std::move(columns);
  return *this;
}

GraphSheet& GraphSheet::row(NodeVtablePtr primary, const void* row_ref, std::vector<Text> cells) {
  begin_row(primary, row_ref);
  for (std::size_t i = 0; i < cells.size(); i++) {
    Text value = cells[i];
    if (!value) continue;  // sparse: an empty logical column is not landable
    auto vt = std::make_shared<NodeVtable>();
    vt->control_type = &controls::types::text;
    vt->announcements = {NodeAnnouncement([value] {
      std::string v = value();
      return blank(v) ? loc::text("value.blank") : v;
    })};
    vt->search_text = row_name_;  // type-ahead matches the row's name from any cell
    emit_cell(vt, static_cast<int>(i) + 1);
  }
  wire_vertical();
  return *this;
}

GraphSheet& GraphSheet::row_at(NodeVtablePtr primary, const void* row_ref, std::vector<std::pair<int, NodeVtablePtr>> cells) {
  begin_row(primary, row_ref);
  for (auto& [col, vt] : cells)
    if (vt) emit_cell(vt, col);
  wire_vertical();
  return *this;
}

GraphSheet& GraphSheet::headings(std::vector<NodeVtablePtr> cells) {
  if (cells.empty() || !cells[0]) return *this;
  in_headings_ = true;
  for (const NodeVtablePtr& vt : cells)
    if (vt) vt->exclude_from_search = true;
  begin_row(cells[0], nullptr);
  row_name_ = {};            // landing on a heading from a row says the heading alone
  row_activate_ = nullptr;   // a heading does only what it does itself
  row_secondary_ = nullptr;
  row_reveal_ = nullptr;
  for (std::size_t i = 1; i < cells.size(); i++)
    if (cells[i]) emit_cell(cells[i], static_cast<int>(i));
  // Up from any heading leaves the table where Up from the first one does (to what stands above it).
  for (std::size_t i = 1; i < row_cells_.size(); i++) b_.copy_edge(row_cells_[i].id, GraphDir::Up, row_cells_.front().id);
  wire_vertical();
  in_headings_ = false;
  return *this;
}

GraphSheet& GraphSheet::line(NodeVtablePtr vt) {
  begin_row(vt, nullptr);
  wire_vertical();
  return *this;
}

void GraphSheet::begin_row(const NodeVtablePtr& primary, const void* row_ref) {
  row_ref_ = row_ref;
  row_++;
  prev_row_ = std::move(row_cells_);
  prev_row_name_ = std::move(row_name_);
  row_cells_.clear();
  // The row's name for vertical edge labels = the primary's label (its first announcement part).
  row_name_ = !primary->announcements.empty() ? primary->announcements[0].text : Text{};
  // The row IS its primary: every cell in it answers Enter and Backspace like the primary (inherited in emit_cell).
  row_activate_ = primary->on_activate;
  row_secondary_ = primary->on_secondary;
  row_reveal_ = primary->on_reveal;
  emit_cell(primary, 0);
}

void GraphSheet::close_region() {
  if (context_open_) { b_.pop_context(); context_open_ = false; }
  // Rows DO chain across a region boundary: the previous-row link carries over region().
  columns_.clear();
}

void GraphSheet::emit_cell(const NodeVtablePtr& vt, int col) {
  if (col > 0) {
    if (!vt->on_activate) vt->on_activate = row_activate_;
    if (!vt->on_secondary) vt->on_secondary = row_secondary_;
    if (!vt->on_reveal) vt->on_reveal = row_reveal_;   // a cell is in view when its row is
  }
  vt->column = col;  // the engine keeps the column across a vanished row and a type-ahead landing
  // DATA rows join this sheet's landing group (a vanished row lands on a neighbouring row of the same list, never
  // on a lead line, a header or another panel). Static lines stay out.
  if (row_ref_ != nullptr) vt->land_group = key_;

  // Identity keys when the row has a domain object: stable across reorders and removals (the primary also carries
  // the reference, so focus follows a row that moved). Positional keys only for static lines.
  const std::string skey = row_ref_ != nullptr
                               ? std::format("{}row{:x}c{}", key_, reinterpret_cast<std::uintptr_t>(row_ref_), col)
                               : std::format("{}r{}c{}", key_, row_, col);
  const ControlId id = row_ref_ != nullptr && col == 0 && follow_row_refs ? ControlId::referenced(row_ref_, Key(skey))
                                                                          : ControlId::structural(Key(skey));
  b_.add_node(id, vt);

  // Left/right to the nearest EMITTED cell, labelled with the destination column's header (none onto the primary,
  // whose full readout identifies it).
  if (!row_cells_.empty()) {
    const CellRef& left = row_cells_.back();
    b_.connect(id, GraphDir::Left, left.id, left.col == 0 || in_headings_ ? std::string() : header(left.col));
    b_.connect(left.id, GraphDir::Right, id, in_headings_ ? std::string() : header(col));
  }
  row_cells_.push_back({col, id});
}

// Vertical edges between the finished row and the one before: the same LOGICAL column where both have it, else the
// other row's primary (a ragged row never dead-ends). A label names the destination ROW when landing off the
// primary; a landing on column 0 stays unlabelled, since the primary's parts read the row.
// The row names are read when an edge is crossed, not here: a row's name may cost a call into the game, and
// every row is wired on every render.
void GraphSheet::wire_vertical() {
  if (prev_row_.empty()) return;
  for (const CellRef& cell : row_cells_) {
    const CellRef* match = find_at(prev_row_, cell.col);
    const ControlId& to = (match ? *match : prev_row_.front()).id;
    if (match && cell.col > 0 && prev_row_name_) b_.connect_lazy(cell.id, GraphDir::Up, to, prev_row_name_);
    else b_.connect(cell.id, GraphDir::Up, to);
  }
  for (const CellRef& cell : prev_row_) {
    const CellRef* match = find_at(row_cells_, cell.col);
    const ControlId& to = (match ? *match : row_cells_.front()).id;
    if (match && cell.col > 0 && row_name_) b_.connect_lazy(cell.id, GraphDir::Down, to, row_name_);
    else b_.connect(cell.id, GraphDir::Down, to);
  }
}

const GraphSheet::CellRef* GraphSheet::find_at(const std::vector<CellRef>& row, int col) {
  for (const CellRef& c : row)
    if (c.col == col) return &c;
  return nullptr;
}

std::string GraphSheet::header(int col) const {
  return col >= 1 && static_cast<std::size_t>(col) <= columns_.size() ? columns_[static_cast<std::size_t>(col) - 1] : std::string();
}

}  // namespace ck3::core
