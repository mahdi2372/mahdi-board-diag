#include <catch2/catch_test_macros.hpp>
#include "db/DatabaseManager.hpp"
#include "db/DeviceRepository.hpp"
#include "db/SessionRepository.hpp"

using namespace mahdi::db;
using namespace mahdi::core;

TEST_CASE("SQLite Schema seeds OEMs, imports board pack, and enforces epistemic integrity", "[db]") {
    DatabaseManager db;
    REQUIRE(db.Open(":memory:"));

    DeviceRepository dev_repo(db);
    SessionRepository ses_repo(db);

    const auto mfgs = dev_repo.ListManufacturers();
    REQUIRE(mfgs.size() >= 9);

    DeviceModelRecord dm;
    dm.manufacturer_id = mfgs[0].id; // Samsung
    dm.marketing_name = "Galaxy Test Phone";
    dm.model_code = "SM-TEST01";
    dm.soc_platform = "Snapdragon 8 Gen 2";
    int64_t mid = dev_repo.CreateDeviceModel(dm);
    REQUIRE(mid > 0);

    BoardRevisionRecord rev;
    rev.device_model_id = mid;
    rev.revision_code = "REV 1.0";
    rev.epistemic_tier = EpistemicTier::Verified;
    rev.source_doc_ref = "TEST_BOARDVIEW";
    int64_t rid = dev_repo.CreateBoardRevision(rev);
    REQUIRE(rid > 0);

    const char* pack = R"({
      "source_doc_ref": "GOLDEN_TEST_PACK",
      "power_rails": [
        {"rail_name": "VBAT", "rail_category": "PRIMARY_BATT", "nominal_v": 4.2, "min_v": 3.5, "max_v": 4.45, "epistemic_tier": "VERIFIED"},
        {"rail_name": "VPH_PWR", "rail_category": "SYSTEM_PWR", "nominal_v": 3.8, "min_v": 3.4, "max_v": 4.4, "epistemic_tier": "VERIFIED"}
      ],
      "nets": [{"net_name": "VPH_PWR", "power_rail": "VPH_PWR", "epistemic_tier": "VERIFIED"}],
      "components": [
        {"designator": "C4001", "comp_type": "CAPACITOR", "nominal_value": "10uF", "bbox_x": 0.2, "bbox_y": 0.3,
         "pins": [{"pin_number": "1", "net_name": "VPH_PWR"}]}
      ],
      "reference_measurements": [
        {"target_kind": "RAIL", "rail_name": "VPH_PWR", "quantity_type": "OHM_4W", "normal_min": 120.0, "normal_typical": 450.0, "normal_max": 1000000.0, "unit": "Ohm", "epistemic_tier": "VERIFIED"}
      ]
    })";

    std::string summary;
    REQUIRE(dev_repo.ImportBoardPackJson(rid, pack, summary));
    REQUIRE(dev_repo.ListRailsForRevision(rid).size() == 2);
    REQUIRE(dev_repo.ListComponentsForRevision(rid).size() == 1);
    REQUIRE(dev_repo.ListReferenceMeasurements(rid).size() == 1);

    // Schema constraint MUST reject non-MEASURED rows in measured_samples
    REQUIRE_FALSE(db.Execute(
        "INSERT INTO diagnostic_sessions (session_uuid, test_mode) VALUES ('S1', 'MANUAL_ASSISTED');"
        "INSERT INTO measured_samples (session_id, quantity_type, measured_value, uncertainty_abs, unit, range_used, instrument_uid, cal_valid, epistemic_tier) "
        "VALUES (1, 'VOLT_DC', 3.8, 0.01, 'V', 'R0', 'FAKE', 1, 'INFERRED');"));

    DiagnosticSessionRecord s;
    s.session_uuid = "SES-UNIT-1";
    s.board_rev_id = rid;
    int64_t sid = ses_repo.CreateSession(s);
    REQUIRE(sid > 0);

    MeasuredSampleDbRecord ms;
    ms.session_id = sid;
    ms.power_rail_id = dev_repo.ListRailsForRevision(rid)[1].id;
    ms.quantity_type = "OHM_4W";
    ms.measured_value = 0.35;
    ms.uncertainty_abs = 0.02;
    ms.unit = "Ohm";
    ms.range_used = "R0";
    ms.instrument_uid = "POD-UID-1";
    ms.cal_valid = true;
    REQUIRE(ses_repo.InsertMeasuredSample(ms) > 0);
    REQUIRE(ses_repo.ListMeasuredSamples(sid).size() == 1);
}
