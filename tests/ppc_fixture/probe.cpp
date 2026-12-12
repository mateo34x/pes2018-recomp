// SPDX-License-Identifier: GPL-3.0-only
#include "ppc_recomp_shared.h"
#include "fixture_layout.h"
#include "guest_functions.h"
#include "probe.h"

#include <array>
#include <bit>
#include <cstring>

namespace
{
    constexpr uint32_t Data = guest::kFarBase + 0x10000;
    constexpr uint64_t SavedLR = 0x12340000;
    constexpr std::array<uint32_t, 4> Vector{0x01020304, 7, 0x80000001, 0xFFFFFFFF};

    void StoreWord(uint8_t* base, uint32_t offset, uint32_t value)
    {
        const uint32_t encoded = __builtin_bswap32(value);
        std::memcpy(base + Data + offset, &encoded, sizeof(encoded));
    }

    uint32_t LoadWord(const uint8_t* base, uint32_t offset)
    {
        uint32_t encoded = 0;
        std::memcpy(&encoded, base + Data + offset, sizeof(encoded));
        return __builtin_bswap32(encoded);
    }

    void StoreDouble(uint8_t* base, uint32_t offset, double value)
    {
        const uint64_t encoded = __builtin_bswap64(std::bit_cast<uint64_t>(value));
        std::memcpy(base + Data + offset, &encoded, sizeof(encoded));
    }

    double LoadDouble(const uint8_t* base, uint32_t offset)
    {
        uint64_t encoded = 0;
        std::memcpy(&encoded, base + Data + offset, sizeof(encoded));
        return std::bit_cast<double>(__builtin_bswap64(encoded));
    }

    PPCFunc* Lookup(const uint8_t* base, uint32_t address)
    {
        PPCFunc* function = nullptr;
        std::memcpy(&function, base + guest::FunctionSlotOffset(address, PPC_CODE_BASE), sizeof(function));
        return function;
    }
}

const char* RunPpcFixture(const char* privateDirectory)
{
    if (!guest::Base() && !guest::Initialise({PPC_IMAGE_BASE, PPC_IMAGE_SIZE, PPC_CODE_SIZE}, privateDirectory))
        return "reserva de memoria";
    auto* base = guest::Base();
    if (!guest::Commit(Data, 112)) return "datos de invitado";
    if (guest::InstallFunctionTable(PPCFuncMappings, PPC_CODE_BASE, PPC_CODE_SIZE) != 3)
        return "tabla de funciones";
    PPCFunc* entry = Lookup(base, PES_FIXTURE_ENTRY);
    PPCFunc* direct = Lookup(base, PES_FIXTURE_DIRECT);
    PPCFunc* indirect = Lookup(base, PES_FIXTURE_INDIRECT);
    if (entry != _xstart || !direct || !indirect || direct == indirect)
        return "entradas de funciones generadas";

    std::memset(base + Data, 0, 112);
    StoreDouble(base, 16, 1.25);
    StoreDouble(base, 24, 2.5);
    for (size_t i = 0; i < Vector.size(); ++i) StoreWord(base, 64 + uint32_t(i) * 4, Vector[i]);

    PPCContext ctx{};
    ctx.r3.u32 = Data;
    ctx.r4.u32 = PES_FIXTURE_INDIRECT;
    ctx.lr = SavedLR;
    ctx.fpscr.loadFromHost();
    entry(ctx, base);

    if (ctx.r5.u32 != 94 || !ctx.cr2.eq || ctx.lr != SavedLR ||
        ctx.r12.u64 != PES_FIXTURE_ENTRY + 0x34 || ctx.ctr.u32 != PES_FIXTURE_INDIRECT)
        return "aritmetica, CR, LR o CTR";
    if (ctx.r7.u32 != 1187 || LoadWord(base, 4) != 1187)
        return "llamadas directa e indirecta";
    if (LoadWord(base, 8) != 1) return "acarreo XER";
    if (LoadWord(base, 0) != 377 || ctx.cr0.eq || ctx.reservation)
        return "lwarx/stwcx. o memoria big-endian";
    if (ctx.f3.f64 != 3.75 || LoadDouble(base, 32) != 3.75)
        return "registros de punto flotante";
    for (size_t i = 0; i < Vector.size(); ++i)
    {
        if (LoadWord(base, 80 + uint32_t(i) * 4) != Vector[i] * 2u) return "VMX y bytes vectoriales";
        if (LoadWord(base, 96 + uint32_t(i) * 4) != Vector[i] * 2u) return "registro alto VMX128";
    }
    return nullptr;
}
