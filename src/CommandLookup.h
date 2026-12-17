#pragma once

#include <cstdint>
#include <cstring>
#include <cstddef>

namespace settings::blueprint {

// UE4.26 Win64, FF7RModToolsAPI 1.0.0-Beta only. These indices describe
// the decoded Kismet expression in *this mod*. No addresses belong to the
// game executable. Values are unaligned VM operands, never native pointers
// to dereference here.
class CommandLookup {
public:
    using Id=uintptr_t;
    static constexpr size_t scriptSize=1416;
    struct Script {
        Id function;
        uint8_t* data;
        size_t length;
    };

    bool Attach(Script script,Id getInstance,Id legacy,Id stock) {
        if (bound.function || !script.function || !script.data || script.length!=scriptSize ||
            !getInstance || !legacy || !stock || legacy==stock) return false;

        auto p=script.data;
        // Match the decoded expression as a unit. Each data reference
        // must point back to the local assigned by the preceding step.
        Reader code{p};
        if (!code.Take(PushExecutionFlow) || code.Jump()>=scriptSize ||
            !code.Take(LetObject) || !code.Take(Local)) return false;
        const auto instance=code.Reference();
        if (!instance || !code.Take(CallMath) || code.Reference()!=getInstance ||
            !code.Take(Local) || !code.Reference() || !code.Take(EndArguments)) return false;

        const auto cast=code.Assignment();
        if (!cast || !code.Take(DynamicCast)) return false;
        const size_t position=code.offset;
        if (code.Reference()!=legacy || !code.Take(Local) || code.Reference()!=instance) return false;

        const auto success=code.Assignment();
        if (!success || !code.Take(PrimitiveCast) || !code.Take(ObjectToBool) ||
            !code.Take(Local) || code.Reference()!=cast || !code.Take(PopIfFalse) ||
            !code.Take(Local) || code.Reference()!=success || !code.Take(Context) ||
            p[scriptSize-1]!=EndScript) return false;
        for (size_t i=0;i<=scriptSize-sizeof(Id);++i)
            if (i!=position && Operand(p+i)==legacy) return false;

        target=position;
        original=legacy;
        replacement=stock;
        bound=script;
        std::memcpy(p+target,&replacement,sizeof replacement);
        return true;
    }

    bool Active() const { return bound.function!=0; }

    // Re-resolve the method and script before release. A new world may
    // already own a different function, or another provider may have intervened.
    bool Release(Script current,Id legacy) {
        auto previous=bound;
        bound={};
        if (!previous.function || current.function!=previous.function ||
            current.data!=previous.data || current.length!=previous.length ||
            legacy!=original || current.data[target-1]!=DynamicCast ||
            Operand(current.data+target)!=replacement) return false;
        std::memcpy(current.data+target,&original,sizeof original);
        return true;
    }

private:
    static_assert(sizeof(Id)==8);
    // EExprToken and ECastToken from CoreUObject/Public/UObject/Script.h.
    enum Token : uint8_t {
        Local=0x00, Let=0x0f, EndArguments=0x16, Context=0x19, DynamicCast=0x2e,
        PrimitiveCast=0x38, ObjectToBool=0x47, PushExecutionFlow=0x4c,
        PopIfFalse=0x4f, EndScript=0x53, LetObject=0x5f, CallMath=0x68
    };
    struct Reader {
        const uint8_t* data;
        size_t offset{};
        bool Take(Token expected) {
            return offset<scriptSize && data[offset++]==expected;
        }
        uint32_t Jump() {
            uint32_t result{};
            if (offset>scriptSize-sizeof result) return UINT32_MAX;
            std::memcpy(&result,data+offset,sizeof result);
            offset+=sizeof result;
            return result;
        }
        Id Reference() {
            if (offset>scriptSize-sizeof(Id)) return 0;
            auto value=Operand(data+offset);
            offset+=sizeof(Id);
            return value;
        }
        Id Assignment() {
            // Let includes an optional property reference before the target.
            if (!Take(Let)) return 0;
            Reference();
            return Take(Local) ? Reference() : 0;
        }
    };
    size_t target{};
    static Id Operand(const uint8_t* at) {
        Id value{};
        std::memcpy(&value,at,sizeof value);
        return value;
    }
    Script bound{};
    Id original{},replacement{};
};
}
