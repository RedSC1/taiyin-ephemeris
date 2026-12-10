#ifndef TAIYIN_RUNTIME_MAJOR_BODY_APPARENT_INTERNAL_H
#define TAIYIN_RUNTIME_MAJOR_BODY_APPARENT_INTERNAL_H

#include "taiyin/runtime/major_body_apparent.h"

namespace taiyin {
namespace runtime {

struct RuntimeStateEvalContext;

// Use the caller's routing and source tracker instead of the global defaults.
Status eval_major_body_apparent_batch_in_context(
    const RuntimeStateEvalContext& context,
    const MajorBodyApparentBatchRequest& request,
    MajorBodyApparentBatchResult* out,
    EphemerisEvalDiagnostic* diagnostic
) noexcept;

}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_MAJOR_BODY_APPARENT_INTERNAL_H
