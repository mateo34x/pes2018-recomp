// SPDX-License-Identifier: GPL-3.0-only
#import "FileInspection.h"
#include "install/crypto.h"
#include "install/xex.h"
#include "ios/read_only_mount.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <exception>

namespace
{
    NSString* const FolderBookmark = @"RuntimeFolderBookmark";

    NSString* InspectExecutable(const ios_host::ReadOnlyMount& mount, NSString* expected, bool& verified)
    {
        constexpr size_t expectedSize = 31674368;
        std::error_code error;
        const auto xex = mount.Open("default.xex", error);
        struct stat info{};
        if (!xex.Stat(info)) return @"No se puede leer default.xex en la raíz de la carpeta.";
        if (info.st_size != expectedSize) return @"El tamaño de default.xex difiere del perfil preliminar.";

        // Hash and inspect the selected descriptor without mapping the XEX.
        std::array<uint8_t, 64 * 1024> bytes;
        if (xex.ReadAt(0, bytes, error) != bytes.size()) return @"No se pudo leer la cabecera XEX2.";
        install::xex::Info metadata;
        if (!install::xex::ReadInfo(bytes, metadata))
            return @"La cabecera XEX2 es inválida o supera el límite de lectura de metadatos.";
        install::crypto::Sha256 hash;
        hash.Update(bytes.data(), bytes.size());
        for (size_t offset = bytes.size(); offset < expectedSize;)
        {
            const size_t length = std::min(expectedSize - offset, bytes.size());
            if (xex.ReadAt(offset, std::span(bytes).first(length), error) != length)
                return @"No se pudo leer el ejecutable completo.";
            hash.Update(bytes.data(), length);
            offset += length;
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
        verified = expected.length && [expected.lowercaseString isEqualToString:sha];
        if (expected.length && !verified)
            return [NSString stringWithFormat:@"%@\nEl SHA-256 difiere del esperado.\nSHA-256: %@", identity, sha];

        NSString* profile = @"Identidad de cabecera coherente con el perfil upstream.";
        if (metadata.titleId != 0x4A3007D3 || metadata.mediaId != 0x1CB7BE36 ||
            metadata.imageBase != 0x82000000 || metadata.entryPoint != 0x824366D8)
            profile = @"La identidad XEX2 difiere del perfil upstream.";
        else if (metadata.version != 16)
            profile = [NSString stringWithFormat:@"El perfil upstream declara versión XEX 16. Este archivo declara %u.",
                                                 metadata.version];
        return [NSString stringWithFormat:@"%@\n%@\nSHA-256: %@\n%@", identity, profile, sha,
            verified ? @"Coincide con el SHA-256 indicado." : @"SHA-256 sin referencia asociada."];
    }

    NSString* InspectArchives(NSURL* folder, const ios_host::ReadOnlyMount& mount)
    {
        NSString* prefix = folder.path;
        if (![prefix hasSuffix:@"/"]) prefix = [prefix stringByAppendingString:@"/"];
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
            NSString* path = url.path;
            if (![path hasPrefix:prefix]) { ++unreadable; continue; }
            NSString* relative = [path substringFromIndex:prefix.length];
            const char* encoded = relative.fileSystemRepresentation;
            if (!encoded) { ++unreadable; continue; }
            std::error_code error;
            const auto cpk = mount.Open(encoded, error);
            std::array<uint8_t, 4> magic;
            if (cpk && cpk.ReadAt(0, magic, error) == magic.size() && std::memcmp(magic.data(), "CPK ", 4) == 0)
                ++valid;
            else
                ++unreadable;
        }
        if (enumerationFailed || !entries) return @"No se pudo completar el inventario de la carpeta.";
        std::error_code error;
        const bool hasArtwork = bool(mount.Open("nxeart", error));
        NSNumber* freeBytes = nil;
        [[NSURL fileURLWithPath:NSHomeDirectory()] getResourceValue:&freeBytes
            forKey:NSURLVolumeAvailableCapacityKey error:nullptr];
        NSString* capacity = freeBytes ?
            [NSByteCountFormatter stringFromByteCount:freeBytes.longLongValue countStyle:NSByteCountFormatterCountStyleFile] :
            @"no disponible";
        return [NSString stringWithFormat:@"CPK legibles: %lu (referencia: 36) · con error: %lu\n"
            "nxeart: %@ · espacio libre: %@\n%@",
            (unsigned long)valid, (unsigned long)unreadable, hasArtwork ? @"legible" : @"ausente", capacity,
            valid ? @"Inventario de cabeceras CPK completado. Falta verificar el conjunto requerido." :
                    @"No se encontró ningún CPK legible."];
    }

    NSString* InspectFolder(NSURL* folder, NSString* expected, bool updateBookmark)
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
                    try
                    {
                        const ios_host::ReadOnlyMount mount(readable.fileSystemRepresentation);
                        if (!mount) { result = @"No se pudo abrir la carpeta con permisos de lectura."; return; }
                        bool verified = false;
                        NSString* executable = InspectExecutable(mount, expected, verified);
                        NSString* archives = InspectArchives(readable, mount);
                        result = [NSString stringWithFormat:@"%@\n%@", executable, archives];
                        if (!updateBookmark) return;
                        if (expected.length && !verified)
                        {
                            result = [result stringByAppendingString:@"\nSe conserva la selección anterior hasta verificar el SHA-256 de referencia."];
                            return;
                        }
                        NSData* bookmark = [folder bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil
                            relativeToURL:nil error:nullptr];
                        if (bookmark) [NSUserDefaults.standardUserDefaults setObject:bookmark forKey:FolderBookmark];
                        result = [result stringByAppendingString:bookmark ?
                            @"\nCarpeta guardada para volver a abrirla." : @"\nEl proveedor solo concedió acceso temporal."];
                    }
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
}

NSString* InspectGameFolder(NSURL* folder, NSString* expectedSHA256)
{
    return InspectFolder(folder, expectedSHA256, true);
}

NSString* InspectSavedGameFolder()
{
    NSData* bookmark = [NSUserDefaults.standardUserDefaults dataForKey:FolderBookmark];
    if (!bookmark) return @"Selecciona una carpeta en Archivos.";
    BOOL stale = NO;
    NSURL* folder = [NSURL URLByResolvingBookmarkData:bookmark options:0
        relativeToURL:nil bookmarkDataIsStale:&stale error:nullptr];
    if (!folder) return @"El permiso de la carpeta caducó. Vuelve a seleccionarla en Archivos.";
    return InspectFolder(folder, nil, stale);
}

BOOL HasSavedGameFolder() { return [NSUserDefaults.standardUserDefaults dataForKey:FolderBookmark] != nil; }

void ForgetGameFolder() { [NSUserDefaults.standardUserDefaults removeObjectForKey:FolderBookmark]; }
