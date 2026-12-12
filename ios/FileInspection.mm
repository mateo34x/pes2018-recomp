// SPDX-License-Identifier: GPL-3.0-only
#import "FileInspection.h"
#include "install/crypto.h"
#include "install/xex.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <exception>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
    struct File
    {
        int fd;
        explicit File(NSURL* url) : fd(open(url.fileSystemRepresentation, O_RDONLY | O_NOFOLLOW | O_NONBLOCK)) {}
        ~File() { if (fd >= 0) close(fd); }
        bool Stat(struct stat& info) const { return fd >= 0 && fstat(fd, &info) == 0 && S_ISREG(info.st_mode); }
        bool Read(void* data, size_t count) const
        {
            auto* bytes = static_cast<uint8_t*>(data);
            while (count)
            {
                const auto done = read(fd, bytes, count);
                if (done < 0 && errno == EINTR) continue;
                if (done <= 0) return false;
                bytes += done;
                count -= static_cast<size_t>(done);
            }
            return true;
        }
    };

    NSString* Inspect(NSURL* folder, NSString* expected)
    {
        constexpr size_t expectedSize = 31674368;
        const File xex([folder URLByAppendingPathComponent:@"default.xex" isDirectory:NO]);
        struct stat info{};
        if (!xex.Stat(info)) return @"No se puede leer default.xex. Selecciona la carpeta que lo contiene.";
        if (info.st_size != expectedSize) return @"El tamaño de default.xex difiere del perfil preliminar.";

        // The optional headers for the supported profile fit in the first
        // block. Hash the rest with the same buffer to avoid retaining the XEX.
        std::array<uint8_t, 64 * 1024> bytes;
        if (!xex.Read(bytes.data(), bytes.size())) return @"No se pudo leer la cabecera XEX2.";
        install::xex::Info metadata;
        if (!install::xex::ReadInfo(bytes, metadata))
            return @"La cabecera XEX2 es inválida o excede el límite de lectura de metadatos.";
        install::crypto::Sha256 hash;
        hash.Update(bytes.data(), bytes.size());
        for (size_t left = expectedSize - bytes.size(); left;)
        {
            const size_t length = std::min(left, bytes.size());
            if (!xex.Read(bytes.data(), length)) return @"No se pudo leer el ejecutable completo.";
            hash.Update(bytes.data(), length);
            left -= length;
        }
        struct stat after{};
        if (!xex.Stat(after) || after.st_size != info.st_size ||
            after.st_mtimespec.tv_sec != info.st_mtimespec.tv_sec ||
            after.st_mtimespec.tv_nsec != info.st_mtimespec.tv_nsec ||
            after.st_ctimespec.tv_sec != info.st_ctimespec.tv_sec ||
            after.st_ctimespec.tv_nsec != info.st_ctimespec.tv_nsec)
            return @"El ejecutable cambió durante la verificación.";
        NSString* sha = @(hash.FinalHex().c_str());
        NSString* identity = [NSString stringWithFormat:
            @"XEX2 · Title %08X · Media %08X\nBase %08X · Entrada %08X · Versión XEX %u · Base %u",
            metadata.titleId, metadata.mediaId, metadata.imageBase, metadata.entryPoint,
            metadata.version, metadata.baseVersion];
        if (expected.length && ![expected.lowercaseString isEqualToString:sha])
            return [NSString stringWithFormat:@"%@\nEl SHA-256 difiere del esperado.\nSHA-256: %@", identity, sha];

        NSString* profile = @"Identidad de cabecera coherente con el perfil upstream.";
        if (metadata.titleId != 0x4A3007D3 || metadata.mediaId != 0x1CB7BE36 ||
            metadata.imageBase != 0x82000000 || metadata.entryPoint != 0x824366D8)
            profile = @"La identidad XEX2 difiere del perfil upstream.";
        else if (metadata.version != 16)
            profile = [NSString stringWithFormat:@"El perfil upstream declara versión XEX 16. Este archivo declara %u.",
                                                 metadata.version];

        NSUInteger valid = 0;
        NSUInteger unreadable = 0;
        NSFileManager* files = NSFileManager.defaultManager;
        __block BOOL enumerationFailed = NO;
        NSDirectoryEnumerator<NSURL*>* entries = [files enumeratorAtURL:folder
            includingPropertiesForKeys:@[NSURLIsSymbolicLinkKey] options:NSDirectoryEnumerationSkipsHiddenFiles
            errorHandler:^BOOL(NSURL*, NSError*) { enumerationFailed = YES; return NO; }];
        for (NSURL* url in entries)
        {
            NSNumber* symbolic = nil;
            if (![url getResourceValue:&symbolic forKey:NSURLIsSymbolicLinkKey error:nullptr])
                return @"El proveedor denegó el acceso a un recurso de la carpeta.";
            if (symbolic.boolValue) { [entries skipDescendants]; continue; }
            if (![url.pathExtension.lowercaseString isEqualToString:@"cpk"]) continue;
            const File cpk(url);
            char magic[4];
            if (cpk.Stat(info) && cpk.Read(magic, sizeof(magic)) && std::memcmp(magic, "CPK ", 4) == 0)
                ++valid;
            else
                ++unreadable;
        }
        if (enumerationFailed || !entries) return @"No se pudo completar el inventario de la carpeta.";
        const File artwork([folder URLByAppendingPathComponent:@"nxeart" isDirectory:NO]);
        const BOOL hasArtwork = artwork.Stat(info);
        NSNumber* freeBytes = nil;
        [[NSURL fileURLWithPath:NSHomeDirectory()] getResourceValue:&freeBytes
            forKey:NSURLVolumeAvailableCapacityKey error:nullptr];
        NSString* capacity = freeBytes ?
            [NSByteCountFormatter stringFromByteCount:freeBytes.longLongValue countStyle:NSByteCountFormatterCountStyleFile] :
            @"no disponible";
        return [NSString stringWithFormat:
            @"%@\n%@\nSHA-256: %@\n%@\nCPK legibles: %lu (referencia: 36) · con error: %lu\n"
             "nxeart: %@ · espacio libre: %@\n%@",
            identity, profile, sha, expected.length ? @"Coincide con el SHA-256 indicado." : @"Sin SHA-256 de referencia.",
            (unsigned long)valid, (unsigned long)unreadable, hasArtwork ? @"legible" : @"ausente", capacity,
            valid ? @"El conjunto requerido de CPK está pendiente de verificación." : @"No se encontró ningún CPK legible."];
    }
}

NSString* InspectGameFolder(NSURL* folder, NSString* expectedSHA256)
{
    const BOOL accessing = [folder startAccessingSecurityScopedResource];
    @try
    {
        NSError* error = nil;
        __block NSString* result = nil;
        NSFileCoordinator* coordinator = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        [coordinator coordinateReadingItemAtURL:folder options:0 error:&error byAccessor:^(NSURL* readable) {
            @try
            {
                try { result = Inspect(readable, expectedSHA256); }
                catch (const std::exception&) { result = @"No se pudo completar la lectura de la carpeta."; }
            }
            @catch (NSException*) { result = @"El proveedor de Archivos interrumpió la lectura."; }
        }];
        return result ?: @"Archivos denegó el acceso. Comprueba que la carpeta está disponible localmente.";
    }
    @finally
    {
        if (accessing) [folder stopAccessingSecurityScopedResource];
    }
}
