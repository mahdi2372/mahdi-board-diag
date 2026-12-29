#include "db/DeviceRepository.hpp"

#include <nlohmann/json.hpp>
#include <sqlite3.h>

namespace mahdi::db {

namespace {
core::EpistemicTier ParseTier(const std::string& s) {
    if (s == "VERIFIED") return core::EpistemicTier::Verified;
    if (s == "INFERRED") return core::EpistemicTier::Inferred;
    if (s == "MEASURED") return core::EpistemicTier::Measured;
    return core::EpistemicTier::Unknown;
}

const char* TierToDocString(core::EpistemicTier t) {
    if (t == core::EpistemicTier::Verified) return "VERIFIED";
    if (t == core::EpistemicTier::Inferred) return "INFERRED";
    return "UNKNOWN";
}

std::string ColText(sqlite3_stmt* st, int col) {
    const unsigned char* txt = sqlite3_column_text(st, col);
    return txt ? reinterpret_cast<const char*>(txt) : "";
}
} // namespace

std::vector<ManufacturerRecord> DeviceRepository::ListManufacturers() {
    std::vector<ManufacturerRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), "SELECT id, name FROM manufacturers ORDER BY id;", -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            out.push_back({sqlite3_column_int64(st, 0), ColText(st, 1)});
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::CreateDeviceModel(const DeviceModelRecord& m) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO device_models (manufacturer_id, marketing_name, model_code, soc_platform, pmic_family, notes) "
        "VALUES (?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(manufacturer_id, model_code) DO UPDATE SET "
        "marketing_name=excluded.marketing_name, soc_platform=excluded.soc_platform, "
        "pmic_family=excluded.pmic_family, notes=excluded.notes;";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;

    sqlite3_bind_int64(st, 1, m.manufacturer_id);
    sqlite3_bind_text(st, 2, m.marketing_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, m.model_code.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, m.soc_platform.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, m.pmic_family.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 6, m.notes.c_str(), -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) return 0;

    int64_t model_id = 0;
    sqlite3_stmt* q = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(),
                           "SELECT dm.id, mf.name FROM device_models dm "
                           "JOIN manufacturers mf ON dm.manufacturer_id=mf.id "
                           "WHERE dm.manufacturer_id=? AND dm.model_code=?;",
                           -1, &q, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(q, 1, m.manufacturer_id);
        sqlite3_bind_text(q, 2, m.model_code.c_str(), -1, SQLITE_TRANSIENT);
        std::string mfg_name;
        if (sqlite3_step(q) == SQLITE_ROW) {
            model_id = sqlite3_column_int64(q, 0);
            mfg_name = ColText(q, 1);
        }
        sqlite3_finalize(q);

        if (model_id > 0) {
            sqlite3_stmt* fts = nullptr;
            if (sqlite3_prepare_v2(db_.Handle(), "DELETE FROM fts_device_search WHERE model_id=?;", -1, &fts, nullptr) == SQLITE_OK) {
                sqlite3_bind_int64(fts, 1, model_id);
                sqlite3_step(fts);
                sqlite3_finalize(fts);
            }
            if (sqlite3_prepare_v2(db_.Handle(),
                                   "INSERT INTO fts_device_search (model_id, manufacturer, marketing_name, model_code, soc_platform) "
                                   "VALUES (?, ?, ?, ?, ?);", -1, &fts, nullptr) == SQLITE_OK) {
                sqlite3_bind_int64(fts, 1, model_id);
                sqlite3_bind_text(fts, 2, mfg_name.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(fts, 3, m.marketing_name.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(fts, 4, m.model_code.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(fts, 5, m.soc_platform.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_step(fts);
                sqlite3_finalize(fts);
            }
        }
    }
    return model_id;
}

std::vector<DeviceModelRecord> DeviceRepository::SearchModels(const std::string& query, int64_t manufacturer_filter_id) {
    std::vector<DeviceModelRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;

    sqlite3_stmt* st = nullptr;
    std::string sql;
    if (query.empty()) {
        sql = "SELECT dm.id, dm.manufacturer_id, mf.name, dm.marketing_name, dm.model_code, dm.soc_platform, dm.pmic_family, dm.notes "
              "FROM device_models dm JOIN manufacturers mf ON dm.manufacturer_id=mf.id ";
        if (manufacturer_filter_id > 0) sql += "WHERE dm.manufacturer_id=? ";
        sql += "ORDER BY mf.name, dm.marketing_name LIMIT 200;";
        if (sqlite3_prepare_v2(db_.Handle(), sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
            if (manufacturer_filter_id > 0) sqlite3_bind_int64(st, 1, manufacturer_filter_id);
        }
    } else {
        std::string like_q = "%" + query + "%";
        sql = "SELECT dm.id, dm.manufacturer_id, mf.name, dm.marketing_name, dm.model_code, dm.soc_platform, dm.pmic_family, dm.notes "
              "FROM device_models dm JOIN manufacturers mf ON dm.manufacturer_id=mf.id "
              "WHERE (dm.marketing_name LIKE ? OR dm.model_code LIKE ? OR dm.soc_platform LIKE ? OR mf.name LIKE ?) ";
        if (manufacturer_filter_id > 0) sql += "AND dm.manufacturer_id=? ";
        sql += "ORDER BY mf.name, dm.marketing_name LIMIT 200;";
        if (sqlite3_prepare_v2(db_.Handle(), sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(st, 1, like_q.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 2, like_q.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 3, like_q.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 4, like_q.c_str(), -1, SQLITE_TRANSIENT);
            if (manufacturer_filter_id > 0) sqlite3_bind_int64(st, 5, manufacturer_filter_id);
        }
    }

    if (st) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            DeviceModelRecord r;
            r.id = sqlite3_column_int64(st, 0);
            r.manufacturer_id = sqlite3_column_int64(st, 1);
            r.manufacturer_name = ColText(st, 2);
            r.marketing_name = ColText(st, 3);
            r.model_code = ColText(st, 4);
            r.soc_platform = ColText(st, 5);
            r.pmic_family = ColText(st, 6);
            r.notes = ColText(st, 7);
            out.push_back(std::move(r));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::CreateBoardRevision(const BoardRevisionRecord& r) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO board_revisions (device_model_id, revision_code, pcb_silkscreen, board_width_mm, board_height_mm, layer_count, epistemic_tier, source_doc_ref) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(device_model_id, revision_code) DO UPDATE SET "
        "pcb_silkscreen=excluded.pcb_silkscreen, board_width_mm=excluded.board_width_mm, "
        "board_height_mm=excluded.board_height_mm, layer_count=excluded.layer_count, "
        "epistemic_tier=excluded.epistemic_tier, source_doc_ref=excluded.source_doc_ref;";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, r.device_model_id);
    sqlite3_bind_text(st, 2, r.revision_code.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, r.pcb_silkscreen.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(st, 4, r.board_width_mm);
    sqlite3_bind_double(st, 5, r.board_height_mm);
    if (r.layer_count > 0) sqlite3_bind_int(st, 6, r.layer_count); else sqlite3_bind_null(st, 6);
    sqlite3_bind_text(st, 7, TierToDocString(r.epistemic_tier), -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 8, r.source_doc_ref.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) return 0;

    int64_t rev_id = 0;
    sqlite3_stmt* q = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), "SELECT id FROM board_revisions WHERE device_model_id=? AND revision_code=?;", -1, &q, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(q, 1, r.device_model_id);
        sqlite3_bind_text(q, 2, r.revision_code.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(q) == SQLITE_ROW) rev_id = sqlite3_column_int64(q, 0);
        sqlite3_finalize(q);
    }
    return rev_id;
}

std::vector<BoardRevisionRecord> DeviceRepository::ListRevisionsForModel(int64_t device_model_id) {
    std::vector<BoardRevisionRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql = "SELECT id, device_model_id, revision_code, pcb_silkscreen, board_width_mm, board_height_mm, layer_count, epistemic_tier, source_doc_ref "
                      "FROM board_revisions WHERE device_model_id=? ORDER BY id;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, device_model_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            BoardRevisionRecord r;
            r.id = sqlite3_column_int64(st, 0);
            r.device_model_id = sqlite3_column_int64(st, 1);
            r.revision_code = ColText(st, 2);
            r.pcb_silkscreen = ColText(st, 3);
            r.board_width_mm = sqlite3_column_double(st, 4);
            r.board_height_mm = sqlite3_column_double(st, 5);
            r.layer_count = sqlite3_column_int(st, 6);
            r.epistemic_tier = ParseTier(ColText(st, 7));
            r.source_doc_ref = ColText(st, 8);
            out.push_back(std::move(r));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::UpsertBoardImage(const BoardImageRecord& img) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO board_images (board_rev_id, side, image_rel_path, width_px, height_px, px_per_mm, sha256, epistemic_tier) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, img.board_rev_id);
    sqlite3_bind_text(st, 2, img.side.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, img.image_rel_path.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 4, img.width_px);
    sqlite3_bind_int(st, 5, img.height_px);
    sqlite3_bind_double(st, 6, img.px_per_mm);
    sqlite3_bind_text(st, 7, img.sha256.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 8, TierToDocString(img.epistemic_tier), -1, SQLITE_STATIC);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

std::vector<BoardImageRecord> DeviceRepository::ListImagesForRevision(int64_t board_rev_id) {
    std::vector<BoardImageRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(),
                           "SELECT id, board_rev_id, side, image_rel_path, width_px, height_px, px_per_mm, sha256, epistemic_tier "
                           "FROM board_images WHERE board_rev_id=? ORDER BY id;", -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, board_rev_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            BoardImageRecord r;
            r.id = sqlite3_column_int64(st, 0);
            r.board_rev_id = sqlite3_column_int64(st, 1);
            r.side = ColText(st, 2);
            r.image_rel_path = ColText(st, 3);
            r.width_px = sqlite3_column_int(st, 4);
            r.height_px = sqlite3_column_int(st, 5);
            r.px_per_mm = sqlite3_column_double(st, 6);
            r.sha256 = ColText(st, 7);
            r.epistemic_tier = ParseTier(ColText(st, 8));
            out.push_back(std::move(r));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::UpsertPowerRail(const PowerRailRecord& rail) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO power_rails (board_rev_id, rail_name, rail_category, nominal_v, min_v, max_v, max_safe_inj_v, max_safe_inj_a, source_ic, epistemic_tier, source_doc_ref) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(board_rev_id, rail_name) DO UPDATE SET "
        "rail_category=excluded.rail_category, nominal_v=excluded.nominal_v, min_v=excluded.min_v, "
        "max_v=excluded.max_v, max_safe_inj_v=excluded.max_safe_inj_v, max_safe_inj_a=excluded.max_safe_inj_a, "
        "source_ic=excluded.source_ic, epistemic_tier=excluded.epistemic_tier, source_doc_ref=excluded.source_doc_ref;";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, rail.board_rev_id);
    sqlite3_bind_text(st, 2, rail.rail_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, rail.rail_category.c_str(), -1, SQLITE_TRANSIENT);
    if (rail.has_nominal_v) sqlite3_bind_double(st, 4, rail.nominal_v); else sqlite3_bind_null(st, 4);
    sqlite3_bind_double(st, 5, rail.min_v);
    sqlite3_bind_double(st, 6, rail.max_v);
    sqlite3_bind_double(st, 7, rail.max_safe_inj_v);
    sqlite3_bind_double(st, 8, rail.max_safe_inj_a);
    sqlite3_bind_text(st, 9, rail.source_ic.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 10, TierToDocString(rail.epistemic_tier), -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 11, rail.source_doc_ref.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) return 0;

    int64_t id = 0;
    sqlite3_stmt* q = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), "SELECT id FROM power_rails WHERE board_rev_id=? AND rail_name=?;", -1, &q, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(q, 1, rail.board_rev_id);
        sqlite3_bind_text(q, 2, rail.rail_name.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(q) == SQLITE_ROW) id = sqlite3_column_int64(q, 0);
        sqlite3_finalize(q);
    }
    return id;
}

std::vector<PowerRailRecord> DeviceRepository::ListRailsForRevision(int64_t board_rev_id) {
    std::vector<PowerRailRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql =
        "SELECT id, board_rev_id, rail_name, rail_category, nominal_v, min_v, max_v, max_safe_inj_v, max_safe_inj_a, source_ic, epistemic_tier, source_doc_ref "
        "FROM power_rails WHERE board_rev_id=? ORDER BY id;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, board_rev_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            PowerRailRecord r;
            r.id = sqlite3_column_int64(st, 0);
            r.board_rev_id = sqlite3_column_int64(st, 1);
            r.rail_name = ColText(st, 2);
            r.rail_category = ColText(st, 3);
            r.has_nominal_v = (sqlite3_column_type(st, 4) != SQLITE_NULL);
            r.nominal_v = sqlite3_column_double(st, 4);
            r.min_v = sqlite3_column_double(st, 5);
            r.max_v = sqlite3_column_double(st, 6);
            r.max_safe_inj_v = sqlite3_column_double(st, 7);
            r.max_safe_inj_a = sqlite3_column_double(st, 8);
            r.source_ic = ColText(st, 9);
            r.epistemic_tier = ParseTier(ColText(st, 10));
            r.source_doc_ref = ColText(st, 11);
            out.push_back(std::move(r));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::UpsertNet(const NetRecord& net) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO nets (board_rev_id, net_name, power_rail_id, epistemic_tier, source_doc_ref) "
        "VALUES (?, ?, ?, ?, ?) "
        "ON CONFLICT(board_rev_id, net_name) DO UPDATE SET "
        "power_rail_id=excluded.power_rail_id, epistemic_tier=excluded.epistemic_tier, source_doc_ref=excluded.source_doc_ref;";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, net.board_rev_id);
    sqlite3_bind_text(st, 2, net.net_name.c_str(), -1, SQLITE_TRANSIENT);
    if (net.power_rail_id > 0) sqlite3_bind_int64(st, 3, net.power_rail_id); else sqlite3_bind_null(st, 3);
    sqlite3_bind_text(st, 4, TierToDocString(net.epistemic_tier), -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 5, net.source_doc_ref.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) return 0;

    int64_t id = 0;
    sqlite3_stmt* q = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), "SELECT id FROM nets WHERE board_rev_id=? AND net_name=?;", -1, &q, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(q, 1, net.board_rev_id);
        sqlite3_bind_text(q, 2, net.net_name.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(q) == SQLITE_ROW) id = sqlite3_column_int64(q, 0);
        sqlite3_finalize(q);
    }
    return id;
}

std::vector<NetRecord> DeviceRepository::ListNetsForRevision(int64_t board_rev_id) {
    std::vector<NetRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(),
                           "SELECT id, board_rev_id, net_name, power_rail_id, epistemic_tier, source_doc_ref "
                           "FROM nets WHERE board_rev_id=? ORDER BY id;", -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, board_rev_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            NetRecord n;
            n.id = sqlite3_column_int64(st, 0);
            n.board_rev_id = sqlite3_column_int64(st, 1);
            n.net_name = ColText(st, 2);
            n.power_rail_id = sqlite3_column_int64(st, 3);
            n.epistemic_tier = ParseTier(ColText(st, 4));
            n.source_doc_ref = ColText(st, 5);
            out.push_back(std::move(n));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::UpsertComponent(const ComponentRecord& comp) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO components (board_rev_id, designator, comp_type, package_code, nominal_value, side, bbox_x, bbox_y, bbox_w, bbox_h, rotation_deg, epistemic_tier, confidence, source_doc_ref) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(board_rev_id, designator) DO UPDATE SET "
        "comp_type=excluded.comp_type, package_code=excluded.package_code, nominal_value=excluded.nominal_value, "
        "side=excluded.side, bbox_x=excluded.bbox_x, bbox_y=excluded.bbox_y, bbox_w=excluded.bbox_w, bbox_h=excluded.bbox_h, "
        "rotation_deg=excluded.rotation_deg, epistemic_tier=excluded.epistemic_tier, confidence=excluded.confidence, source_doc_ref=excluded.source_doc_ref;";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, comp.board_rev_id);
    sqlite3_bind_text(st, 2, comp.designator.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, comp.comp_type.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, comp.package_code.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, comp.nominal_value.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 6, comp.side.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(st, 7, comp.bbox_x);
    sqlite3_bind_double(st, 8, comp.bbox_y);
    sqlite3_bind_double(st, 9, comp.bbox_w);
    sqlite3_bind_double(st, 10, comp.bbox_h);
    sqlite3_bind_double(st, 11, comp.rotation_deg);
    sqlite3_bind_text(st, 12, TierToDocString(comp.epistemic_tier), -1, SQLITE_STATIC);
    if (comp.epistemic_tier == core::EpistemicTier::Inferred) sqlite3_bind_double(st, 13, comp.confidence);
    else sqlite3_bind_null(st, 13);
    sqlite3_bind_text(st, 14, comp.source_doc_ref.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) return 0;

    int64_t id = 0;
    sqlite3_stmt* q = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), "SELECT id FROM components WHERE board_rev_id=? AND designator=?;", -1, &q, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(q, 1, comp.board_rev_id);
        sqlite3_bind_text(q, 2, comp.designator.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(q) == SQLITE_ROW) id = sqlite3_column_int64(q, 0);
        sqlite3_finalize(q);
    }
    return id;
}

std::vector<ComponentRecord> DeviceRepository::ListComponentsForRevision(int64_t board_rev_id) {
    std::vector<ComponentRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql =
        "SELECT id, board_rev_id, designator, comp_type, package_code, nominal_value, side, "
        "bbox_x, bbox_y, bbox_w, bbox_h, rotation_deg, epistemic_tier, confidence, source_doc_ref "
        "FROM components WHERE board_rev_id=? ORDER BY id;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, board_rev_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            ComponentRecord c;
            c.id = sqlite3_column_int64(st, 0);
            c.board_rev_id = sqlite3_column_int64(st, 1);
            c.designator = ColText(st, 2);
            c.comp_type = ColText(st, 3);
            c.package_code = ColText(st, 4);
            c.nominal_value = ColText(st, 5);
            c.side = ColText(st, 6);
            c.bbox_x = sqlite3_column_double(st, 7);
            c.bbox_y = sqlite3_column_double(st, 8);
            c.bbox_w = sqlite3_column_double(st, 9);
            c.bbox_h = sqlite3_column_double(st, 10);
            c.rotation_deg = sqlite3_column_double(st, 11);
            c.epistemic_tier = ParseTier(ColText(st, 12));
            c.confidence = sqlite3_column_double(st, 13);
            c.source_doc_ref = ColText(st, 14);
            out.push_back(std::move(c));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::UpsertComponentPin(const ComponentPinRecord& pin) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO component_pins (component_id, pin_number, pin_name, net_id, norm_x, norm_y, epistemic_tier) "
        "VALUES (?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(component_id, pin_number) DO UPDATE SET "
        "pin_name=excluded.pin_name, net_id=excluded.net_id, norm_x=excluded.norm_x, norm_y=excluded.norm_y, epistemic_tier=excluded.epistemic_tier;";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, pin.component_id);
    sqlite3_bind_text(st, 2, pin.pin_number.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, pin.pin_name.c_str(), -1, SQLITE_TRANSIENT);
    if (pin.net_id > 0) sqlite3_bind_int64(st, 4, pin.net_id); else sqlite3_bind_null(st, 4);
    sqlite3_bind_double(st, 5, pin.norm_x);
    sqlite3_bind_double(st, 6, pin.norm_y);
    sqlite3_bind_text(st, 7, TierToDocString(pin.epistemic_tier), -1, SQLITE_STATIC);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

std::vector<ComponentPinRecord> DeviceRepository::ListPinsForRevision(int64_t board_rev_id) {
    std::vector<ComponentPinRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql =
        "SELECT cp.id, cp.component_id, cp.pin_number, cp.pin_name, cp.net_id, cp.norm_x, cp.norm_y, cp.epistemic_tier "
        "FROM component_pins cp JOIN components c ON cp.component_id=c.id "
        "WHERE c.board_rev_id=? ORDER BY cp.id;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, board_rev_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            ComponentPinRecord p;
            p.id = sqlite3_column_int64(st, 0);
            p.component_id = sqlite3_column_int64(st, 1);
            p.pin_number = ColText(st, 2);
            p.pin_name = ColText(st, 3);
            p.net_id = sqlite3_column_int64(st, 4);
            p.norm_x = sqlite3_column_double(st, 5);
            p.norm_y = sqlite3_column_double(st, 6);
            p.epistemic_tier = ParseTier(ColText(st, 7));
            out.push_back(std::move(p));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::AddReferenceMeasurement(const ReferenceMeasurementRecord& ref) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO reference_measurements "
        "(board_rev_id, target_kind, power_rail_id, component_pin_id, component_id, quantity_type, stimulus_desc, normal_min, normal_typical, normal_max, unit, epistemic_tier, source_doc_ref) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, ref.board_rev_id);
    sqlite3_bind_text(st, 2, ref.target_kind.c_str(), -1, SQLITE_TRANSIENT);
    if (ref.power_rail_id > 0) sqlite3_bind_int64(st, 3, ref.power_rail_id); else sqlite3_bind_null(st, 3);
    if (ref.component_pin_id > 0) sqlite3_bind_int64(st, 4, ref.component_pin_id); else sqlite3_bind_null(st, 4);
    if (ref.component_id > 0) sqlite3_bind_int64(st, 5, ref.component_id); else sqlite3_bind_null(st, 5);
    sqlite3_bind_text(st, 6, ref.quantity_type.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 7, ref.stimulus_desc.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(st, 8, ref.normal_min);
    sqlite3_bind_double(st, 9, ref.normal_typical);
    sqlite3_bind_double(st, 10, ref.normal_max);
    sqlite3_bind_text(st, 11, ref.unit.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 12, TierToDocString(ref.epistemic_tier), -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 13, ref.source_doc_ref.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

std::vector<ReferenceMeasurementRecord> DeviceRepository::ListReferenceMeasurements(int64_t board_rev_id) {
    std::vector<ReferenceMeasurementRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql =
        "SELECT id, board_rev_id, target_kind, power_rail_id, component_pin_id, component_id, quantity_type, stimulus_desc, normal_min, normal_typical, normal_max, unit, epistemic_tier, source_doc_ref "
        "FROM reference_measurements WHERE board_rev_id=? ORDER BY id;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, board_rev_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            ReferenceMeasurementRecord r;
            r.id = sqlite3_column_int64(st, 0);
            r.board_rev_id = sqlite3_column_int64(st, 1);
            r.target_kind = ColText(st, 2);
            r.power_rail_id = sqlite3_column_int64(st, 3);
            r.component_pin_id = sqlite3_column_int64(st, 4);
            r.component_id = sqlite3_column_int64(st, 5);
            r.quantity_type = ColText(st, 6);
            r.stimulus_desc = ColText(st, 7);
            r.normal_min = sqlite3_column_double(st, 8);
            r.normal_typical = sqlite3_column_double(st, 9);
            r.normal_max = sqlite3_column_double(st, 10);
            r.unit = ColText(st, 11);
            r.epistemic_tier = ParseTier(ColText(st, 12));
            r.source_doc_ref = ColText(st, 13);
            out.push_back(std::move(r));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t DeviceRepository::AddKnownFault(const KnownFaultRecord& kf) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO known_faults (board_rev_id, fault_title, symptom_summary, affected_rail_id, primary_comp_id, typical_reading, confirmation_steps, repair_notes, source_ref) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, kf.board_rev_id);
    sqlite3_bind_text(st, 2, kf.fault_title.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, kf.symptom_summary.c_str(), -1, SQLITE_TRANSIENT);
    if (kf.affected_rail_id > 0) sqlite3_bind_int64(st, 4, kf.affected_rail_id); else sqlite3_bind_null(st, 4);
    if (kf.primary_comp_id > 0) sqlite3_bind_int64(st, 5, kf.primary_comp_id); else sqlite3_bind_null(st, 5);
    sqlite3_bind_text(st, 6, kf.typical_reading.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 7, kf.confirmation_steps.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 8, kf.repair_notes.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 9, kf.source_ref.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

std::vector<KnownFaultRecord> DeviceRepository::ListKnownFaults(int64_t board_rev_id) {
    std::vector<KnownFaultRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql =
        "SELECT id, board_rev_id, fault_title, symptom_summary, affected_rail_id, primary_comp_id, typical_reading, confirmation_steps, repair_notes, source_ref "
        "FROM known_faults WHERE board_rev_id=? ORDER BY id;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, board_rev_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            KnownFaultRecord k;
            k.id = sqlite3_column_int64(st, 0);
            k.board_rev_id = sqlite3_column_int64(st, 1);
            k.fault_title = ColText(st, 2);
            k.symptom_summary = ColText(st, 3);
            k.affected_rail_id = sqlite3_column_int64(st, 4);
            k.primary_comp_id = sqlite3_column_int64(st, 5);
            k.typical_reading = ColText(st, 6);
            k.confirmation_steps = ColText(st, 7);
            k.repair_notes = ColText(st, 8);
            k.source_ref = ColText(st, 9);
            out.push_back(std::move(k));
        }
        sqlite3_finalize(st);
    }
    return out;
}

bool DeviceRepository::ImportBoardPackJson(int64_t board_rev_id, const std::string& json_text, std::string& out_summary) {
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(json_text);
    } catch (const std::exception& e) {
        out_summary = std::string("Invalid JSON board pack: ") + e.what();
        return false;
    }

    const std::string doc_ref = j.value("source_doc_ref", "USER_IMPORTED_BOARD_PACK");
    int rails_added = 0, nets_added = 0, comps_added = 0, pins_added = 0, refs_added = 0, faults_added = 0;

    if (j.contains("power_rails") && j["power_rails"].is_array()) {
        for (const auto& r : j["power_rails"]) {
            PowerRailRecord rec;
            rec.board_rev_id = board_rev_id;
            rec.rail_name = r.value("rail_name", "");
            if (rec.rail_name.empty()) continue;
            rec.rail_category = r.value("rail_category", "UNKNOWN");
            if (r.contains("nominal_v") && r["nominal_v"].is_number()) {
                rec.has_nominal_v = true;
                rec.nominal_v = r["nominal_v"].get<double>();
            }
            rec.min_v = r.value("min_v", 0.0);
            rec.max_v = r.value("max_v", 0.0);
            rec.max_safe_inj_v = r.value("max_safe_inj_v", 0.0);
            rec.max_safe_inj_a = r.value("max_safe_inj_a", 0.0);
            rec.source_ic = r.value("source_ic", "");
            rec.epistemic_tier = ParseTier(r.value("epistemic_tier", "VERIFIED"));
            rec.source_doc_ref = r.value("source_doc_ref", doc_ref);
            if (UpsertPowerRail(rec) > 0) ++rails_added;
        }
    }

    const auto existing_rails = ListRailsForRevision(board_rev_id);
    auto find_rail_id = [&](const std::string& name) -> int64_t {
        for (const auto& rr : existing_rails) if (rr.rail_name == name) return rr.id;
        return 0;
    };

    if (j.contains("nets") && j["nets"].is_array()) {
        for (const auto& n : j["nets"]) {
            NetRecord rec;
            rec.board_rev_id = board_rev_id;
            rec.net_name = n.value("net_name", "");
            if (rec.net_name.empty()) continue;
            rec.power_rail_id = find_rail_id(n.value("power_rail", ""));
            rec.epistemic_tier = ParseTier(n.value("epistemic_tier", "VERIFIED"));
            rec.source_doc_ref = n.value("source_doc_ref", doc_ref);
            if (UpsertNet(rec) > 0) ++nets_added;
        }
    }

    const auto existing_nets = ListNetsForRevision(board_rev_id);
    auto find_net_id = [&](const std::string& name) -> int64_t {
        for (const auto& nr : existing_nets) if (nr.net_name == name) return nr.id;
        return 0;
    };

    if (j.contains("components") && j["components"].is_array()) {
        for (const auto& c : j["components"]) {
            ComponentRecord rec;
            rec.board_rev_id = board_rev_id;
            rec.designator = c.value("designator", "");
            if (rec.designator.empty()) continue;
            rec.comp_type = c.value("comp_type", "UNKNOWN");
            rec.package_code = c.value("package_code", "");
            rec.nominal_value = c.value("nominal_value", "");
            rec.side = c.value("side", "TOP");
            rec.bbox_x = c.value("bbox_x", 0.0);
            rec.bbox_y = c.value("bbox_y", 0.0);
            rec.bbox_w = c.value("bbox_w", 0.02);
            rec.bbox_h = c.value("bbox_h", 0.02);
            rec.rotation_deg = c.value("rotation_deg", 0.0);
            rec.epistemic_tier = ParseTier(c.value("epistemic_tier", "VERIFIED"));
            rec.source_doc_ref = c.value("source_doc_ref", doc_ref);
            int64_t comp_id = UpsertComponent(rec);
            if (comp_id > 0) {
                ++comps_added;
                if (c.contains("pins") && c["pins"].is_array()) {
                    for (const auto& p : c["pins"]) {
                        ComponentPinRecord pin;
                        pin.component_id = comp_id;
                        pin.pin_number = p.value("pin_number", "");
                        if (pin.pin_number.empty()) continue;
                        pin.pin_name = p.value("pin_name", "");
                        pin.net_id = find_net_id(p.value("net_name", ""));
                        pin.norm_x = p.value("norm_x", rec.bbox_x);
                        pin.norm_y = p.value("norm_y", rec.bbox_y);
                        pin.epistemic_tier = ParseTier(p.value("epistemic_tier", "VERIFIED"));
                        if (UpsertComponentPin(pin) > 0) ++pins_added;
                    }
                }
            }
        }
    }

    const auto existing_comps = ListComponentsForRevision(board_rev_id);
    auto find_comp_id = [&](const std::string& desig) -> int64_t {
        for (const auto& cr : existing_comps) if (cr.designator == desig) return cr.id;
        return 0;
    };

    if (j.contains("reference_measurements") && j["reference_measurements"].is_array()) {
        for (const auto& rm : j["reference_measurements"]) {
            ReferenceMeasurementRecord rec;
            rec.board_rev_id = board_rev_id;
            rec.target_kind = rm.value("target_kind", "RAIL");
            rec.power_rail_id = find_rail_id(rm.value("rail_name", ""));
            rec.component_id = find_comp_id(rm.value("designator", ""));
            rec.quantity_type = rm.value("quantity_type", "OHM_4W");
            rec.stimulus_desc = rm.value("stimulus_desc", "Calibrated probe");
            rec.normal_min = rm.value("normal_min", 0.0);
            rec.normal_typical = rm.value("normal_typical", 0.0);
            rec.normal_max = rm.value("normal_max", 0.0);
            rec.unit = rm.value("unit", "Ohm");
            rec.epistemic_tier = ParseTier(rm.value("epistemic_tier", "VERIFIED"));
            rec.source_doc_ref = rm.value("source_doc_ref", doc_ref);
            if (AddReferenceMeasurement(rec) > 0) ++refs_added;
        }
    }

    if (j.contains("known_faults") && j["known_faults"].is_array()) {
        for (const auto& kf : j["known_faults"]) {
            KnownFaultRecord rec;
            rec.board_rev_id = board_rev_id;
            rec.fault_title = kf.value("fault_title", "");
            if (rec.fault_title.empty()) continue;
            rec.symptom_summary = kf.value("symptom_summary", "");
            rec.affected_rail_id = find_rail_id(kf.value("rail_name", ""));
            rec.primary_comp_id = find_comp_id(kf.value("designator", ""));
            rec.typical_reading = kf.value("typical_reading", "");
            rec.confirmation_steps = kf.value("confirmation_steps", "");
            rec.repair_notes = kf.value("repair_notes", "");
            rec.source_ref = kf.value("source_ref", doc_ref);
            if (AddKnownFault(rec) > 0) ++faults_added;
        }
    }

    out_summary = "Imported: " + std::to_string(rails_added) + " rails, " +
                  std::to_string(nets_added) + " nets, " +
                  std::to_string(comps_added) + " components, " +
                  std::to_string(pins_added) + " pins, " +
                  std::to_string(refs_added) + " ref ranges, " +
                  std::to_string(faults_added) + " known faults.";
    return true;
}

} // namespace mahdi::db
