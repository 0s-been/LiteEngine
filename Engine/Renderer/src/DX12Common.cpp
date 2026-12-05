#include "DX12Common.h"

#include "Core/Assert.h"
#include "Core/Log.h"

namespace le::renderer
{
    void ReportHResultFailure(HRESULT hr, const char* expression, const char* file, int line)
    {
        core::Log::Error("DX12 호출 실패: hr = 0x%08X", static_cast<unsigned int>(hr));
        core::Log::Error("  식: %s", expression);
        core::Log::Error("  위치: %s(%d)", file, line);
        LE_ASSERT(false, "HRESULT 실패");
    }
}
