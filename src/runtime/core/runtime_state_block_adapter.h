#ifndef TAIYIN_RUNTIME_RUNTIME_STATE_BLOCK_ADAPTER_H
#define TAIYIN_RUNTIME_RUNTIME_STATE_BLOCK_ADAPTER_H

#include "taiyin/apparent_position.h"
#include "taiyin/body_id.h"
#include "taiyin/internal/ephemeris_block.h"
#include "taiyin/runtime/ephemeris_engine.h"
#include "taiyin/status.h"
#include "taiyin/vector3.h"

namespace taiyin {
struct SourceSwitchTracker;
namespace runtime {

struct NativeEphemerisStateCache;

// Internal generation token for operation-local prepared state.
// Returns zero if the selected route can execute user callbacks.
uint64_t global_runtime_batch_generation(
    uint64_t route_rule_id, const internal::EphemerisRouteRuleTable* rules) noexcept;

// Equal-epoch relative geometry can use any common origin. Light propagation
// compares two epochs, and aberration needs the receiver's barycentric velocity.
inline int runtime_apparent_origin(int geometric_origin, uint32_t apparent_flags) noexcept {
    return (apparent_flags & (TAIYIN_APPARENT_LIGHT_TIME | TAIYIN_APPARENT_ABERRATION)) != 0u
        ? TAIYIN_BODY_SSB : geometric_origin;
}

struct RuntimeStateEvalContext {
    EphemerisEngine* service;
    bool use_global;
    uint64_t route_rule_id;
    const internal::EphemerisRouteRuleTable* route_rules;
    NativeEphemerisStateCache* epoch_state_cache;
    SplitJulianDate epoch_jd_tdb;
    // Optional per-call execution-fact sink forwarded into EphemerisRequest.
    uint32_t* result_flags;
    // Optional search-operation tracker.  When set, successful evaluations
    // report their winning source id into it and the request's result flags
    // fall back to the tracker's operation word.
    SourceSwitchTracker* source_tracker;

    RuntimeStateEvalContext() noexcept;
};

struct RuntimeCompiledBlockData {
    RuntimeStateEvalContext context;
    int body_id;
    int center_id;
    uint32_t preferred_components;
    mutable SplitJulianDate cached_jd_tdb;
    mutable uint32_t cached_components;
    mutable EphemerisResult cached_result;
    mutable Status last_status;
    mutable EphemerisEvalDiagnostic last_diagnostic;
    mutable bool cache_hit;
    mutable bool evaluated;

    RuntimeCompiledBlockData() noexcept;
};

EphemerisRequest make_runtime_state_request(
    int target_id,
    int center_id,
    const SplitJulianDate& jd_tdb,
    uint32_t components = internal::EPHEMERIS_BLOCK_COMPONENT_STATE,
    uint64_t route_rule_id = 0,
    const internal::EphemerisRouteRuleTable* route_rules = 0
) noexcept;

Status eval_runtime_state_in_context(
    const RuntimeStateEvalContext& context,
    const EphemerisRequest& request,
    EphemerisResult* out,
    EphemerisEvalDiagnostic* diagnostic
) noexcept;

Status eval_runtime_body_state(
    const RuntimeStateEvalContext& context,
    int body_id,
    int center_id,
    const SplitJulianDate& jd_tdb,
    uint32_t components,
    uint64_t route_rule_id,
    const internal::EphemerisRouteRuleTable* route_rules,
    EphemerisResult* out,
    EphemerisEvalDiagnostic* diagnostic
) noexcept;

internal::CompiledEphemerisBlock make_runtime_compiled_block(RuntimeCompiledBlockData* data) noexcept;

void copy_ephemeris_diagnostic(EphemerisEvalDiagnostic* dst, const EphemerisEvalDiagnostic& src) noexcept;

Vector3 runtime_vector_from_array3(const double values[3]) noexcept;
void runtime_vector_to_array3(const Vector3& value, double out[3]) noexcept;

}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_RUNTIME_STATE_BLOCK_ADAPTER_H
