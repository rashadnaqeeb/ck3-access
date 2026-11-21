#pragma once
// Tables. Ported from wotr-access src/UI/GraphSheet.cs: the table/document emitter built on graph primitives, with
// no special composer. One Tab-stop of vertically stacked REGIONS (each a Ctrl+arrow jump target and a context
// level, so entering one announces its title once through the path difference), rows navigated Up/Down with the
// column kept, cells Left/Right. The framing rules ride the graph's own mechanisms:
//  - the column header on a column change = the left/right EDGE LABEL (the destination column's header);
//  - the row's name when off in a data column = the vertical edge label into a non-primary cell;
//  - the row's full readout = the PRIMARY (column 0) cell's announcement parts, which carry the row's data as extra
//    parts: moving down column 0 reads whole rows, each part filterable like any control's;
//  - an empty cell reads the localized "blank".
// Emit the rows of one region, then start the next; finish() closes the last. Raw mode underneath (explicit
// edges), so no automatic positions.
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "core/graph_builder.h"

namespace ck3::core {

class GraphSheet {
 public:
  using Text = std::function<std::string()>;

  // `key_prefix` must be unique among the screen's sheets and stable across rebuilds.
  GraphSheet(GraphBuilder& b, std::string key_prefix) : b_(b), key_(std::move(key_prefix)) {}

  // Whether a row's primary cell carries its domain object as the tier-1 focus reference (the default). Turn off
  // for a sheet whose objects can MOVE to another sheet, so focus stays here on a neighbour instead of following.
  bool follow_row_refs = true;

  // Starts a region: a Ctrl+arrow jump target and a context level ("Claimants, table"). `columns` are the headers
  // of the data cells (column 0, the primary, has none); empty = a plain one-column list. `role` empty = "table"
  // when there are columns, nothing otherwise.
  GraphSheet& region(const std::string& label, std::vector<std::string> columns = {}, const std::string& role = {});

  // One row: the primary cell's vtable plus the data cell values, read-only text. A null entry in `cells` is a
  // gap (not landable). `row_ref` is the row's DOMAIN OBJECT, by address, or null for a static line: pass it
  // whenever rows can appear, vanish or reorder, so a removed row's focus slides to a different identity and the
  // landing is announced (index keys would silently rebadge the next row as the same control).
  GraphSheet& row(NodeVtablePtr primary, const void* row_ref, std::vector<Text> cells = {});
  // A row whose cells are ready-made vtables at explicit logical columns (1-based; 0 is the primary).
  GraphSheet& row_at(NodeVtablePtr primary, const void* row_ref, std::vector<std::pair<int, NodeVtablePtr>> cells);
  // The row of column headings, above the region's data rows (CK3 addition, after Civ V Access's BaseTable: Up from
  // the first row reaches it, and Enter on a heading sorts by it). `cells[i]` is the heading at column i, 0 over the
  // primary; a null one leaves a gap. Each says its own name, so moving along it carries no header labels; it is
  // left out of the type-ahead (which matches row names), and a heading without an action of its own does nothing.
  GraphSheet& headings(std::vector<NodeVtablePtr> cells);
  // A single full-width line (a lead line, a note).
  GraphSheet& line(NodeVtablePtr vt);
  // Closes the last region. Once, after the last row.
  void finish() { close_region(); }

 private:
  struct CellRef { int col; ControlId id; };
  void begin_row(const NodeVtablePtr& primary, const void* row_ref);
  void emit_cell(const NodeVtablePtr& vt, int col);
  void wire_vertical();
  void close_region();
  std::string header(int col) const;
  static const CellRef* find_at(const std::vector<CellRef>& row, int col);

  GraphBuilder& b_;
  std::string key_;
  int region_index_ = -1;
  bool context_open_ = false;
  bool in_headings_ = false;
  std::vector<std::string> columns_;
  int row_ = -1;
  std::vector<CellRef> prev_row_, row_cells_;
  Text row_name_, prev_row_name_;  // the row's primary label, for vertical edge labels
  const void* row_ref_ = nullptr;
  std::function<void()> row_activate_, row_secondary_, row_reveal_;  // the primary's actions, inherited by the row's cells
};

}  // namespace ck3::core
