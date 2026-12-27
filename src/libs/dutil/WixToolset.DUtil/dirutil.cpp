// Copyright (c) .NET Foundation and contributors. All rights reserved. Licensed under the Microsoft Reciprocal License. See LICENSE.TXT file in the project root for full license information.

#include "precomp.h"


// Exit macros
#define DirExitOnLastError(x, s, ...) ExitOnLastErrorSource(DUTIL_SOURCE_DIRUTIL, x, s, __VA_ARGS__)
#define DirExitOnLastErrorDebugTrace(x, s, ...) ExitOnLastErrorDebugTraceSource(DUTIL_SOURCE_DIRUTIL, x, s, __VA_ARGS__)
#define DirExitWithLastError(x, s, ...) ExitWithLastErrorSource(DUTIL_SOURCE_DIRUTIL, x, s, __VA_ARGS__)
#define DirExitOnFailure(x, s, ...) ExitOnFailureSource(DUTIL_SOURCE_DIRUTIL, x, s, __VA_ARGS__)
#define DirExitOnRootFailure(x, s, ...) ExitOnRootFailureSource(DUTIL_SOURCE_DIRUTIL, x, s, __VA_ARGS__)
#define DirExitWithRootFailure(x, e, s, ...) ExitWithRootFailureSource(DUTIL_SOURCE_DIRUTIL, x, e, s, __VA_ARGS__)
#define DirExitOnFailureDebugTrace(x, s, ...) ExitOnFailureDebugTraceSource(DUTIL_SOURCE_DIRUTIL, x, s, __VA_ARGS__)
#define DirExitOnNull(p, x, e, s, ...) ExitOnNullSource(DUTIL_SOURCE_DIRUTIL, p, x, e, s, __VA_ARGS__)
#define DirExitOnNullWithLastError(p, x, s, ...) ExitOnNullWithLastErrorSource(DUTIL_SOURCE_DIRUTIL, p, x, s, __VA_ARGS__)
#define DirExitOnNullDebugTrace(p, x, e, s, ...)  ExitOnNullDebugTraceSource(DUTIL_SOURCE_DIRUTIL, p, x, e, s, __VA_ARGS__)
#define DirExitOnInvalidHandleWithLastError(p, x, s, ...) ExitOnInvalidHandleWithLastErrorSource(DUTIL_SOURCE_DIRUTIL, p, x, s, __VA_ARGS__)
#define DirExitOnWin32Error(e, x, s, ...) ExitOnWin32ErrorSource(DUTIL_SOURCE_DIRUTIL, e, x, s, __VA_ARGS__)
#define DirExitOnGdipFailure(g, x, s, ...) ExitOnGdipFailureSource(DUTIL_SOURCE_DIRUTIL, g, x, s, __VA_ARGS__)
#define DirExitOnPathFailure(x, b, s, ...) ExitOnPathFailureSource(DUTIL_SOURCE_DIRUTIL, x, b, s, __VA_ARGS__)
#define DirExitWithPathLastError(x, s, ...) ExitWithPathLastErrorSource(DUTIL_SOURCE_DIRUTIL, x, s, __VA_ARGS__)


/*******************************************************************
 DirExists

*******************************************************************/
extern "C" BOOL DAPI DirExists(
    __in_z LPCWSTR wzPath,
    __out_opt DWORD *pdwAttributes
    )
{
    Assert(wzPath);

    BOOL fExists = FALSE;

    DWORD dwAttributes = ::GetFileAttributesW(wzPath);
    if (0xFFFFFFFF == dwAttributes) // TODO: figure out why "INVALID_FILE_ATTRIBUTES" can't be used here
    {
        ExitFunction();
    }

    if (dwAttributes & FILE_ATTRIBUTE_DIRECTORY)
    {
        if (pdwAttributes)
        {
            *pdwAttributes = dwAttributes;
        }

        fExists = TRUE;
    }

LExit:
    return fExists;
}


/*******************************************************************
 DirCreateTempPath

 *******************************************************************/
extern "C" HRESULT DAPI DirCreateTempPath(
    __in_z LPCWSTR wzPrefix,
    __out_opt LPWSTR* psczTempFile
    )
{
    return PathCreateTempFile(NULL, NULL, 0, wzPrefix, 0, psczTempFile, NULL);
}


/*******************************************************************
 DirEnsureExists

*******************************************************************/
extern "C" HRESULT DAPI DirEnsureExists(
    __in_z LPCWSTR wzPath,
    __in_opt LPSECURITY_ATTRIBUTES psa
    )
{
    HRESULT hr = S_OK;
    UINT er;

    // try to create this directory
    if (!::CreateDirectoryW(wzPath, psa))
    {
        // if the directory already exists, bail
        er = ::GetLastError();
        if (ERROR_ALREADY_EXISTS == er)
        {
            ExitFunction1(hr = S_OK);
        }
        else if (ERROR_PATH_NOT_FOUND != er && DirExists(wzPath, NULL)) // if the directory happens to exist (don't check if CreateDirectory said it doesn't), declare success.
        {
            ExitFunction1(hr = S_OK);
        }

        // get the parent path and try to create it
        LPWSTR pwzLastSlash = NULL;
        for (LPWSTR pwz = const_cast<LPWSTR>(wzPath); *pwz; ++pwz)
        {
            if (*pwz == L'\\')
            {
                pwzLastSlash = pwz;
            }
        }

        // if there is no parent directory fail
        DirExitOnNullDebugTrace(pwzLastSlash, hr, HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND), "cannot find parent path");

        *pwzLastSlash = L'\0'; // null terminate the parent path
        hr = DirEnsureExists(wzPath, psa);   // recurse!
        *pwzLastSlash = L'\\';  // put the slash back
        DirExitOnFailureDebugTrace(hr, "failed to create path: %ls", wzPath);

        // try to create the directory now that all parents are created
        if (!::CreateDirectoryW(wzPath, psa))
        {
            // if the directory already exists for some reason no error
            er = ::GetLastError();
            if (ERROR_ALREADY_EXISTS == er)
            {
                hr = S_FALSE;
            }
            else
            {
                hr = HRESULT_FROM_WIN32(er);
            }
        }
        else
        {
            hr = S_OK;
        }
    }

LExit:
    return hr;
}


/*******************************************************************
 DirEnsureDelete - removes an entire directory structure

*******************************************************************/
extern "C" HRESULT DAPI DirEnsureDelete(
    __in_z LPCWSTR wzPath,
    __in BOOL fDeleteFiles,
    __in BOOL fRecurse
    )
{
    HRESULT hr = S_OK;
    DWORD dwDeleteFlags = 0;

    dwDeleteFlags |= fDeleteFiles ? DIR_DELETE_FILES : 0;
    dwDeleteFlags |= fRecurse ? DIR_DELETE_RECURSE : 0;

    hr = DirEnsureDeleteEx(wzPath, dwDeleteFlags);
    return hr;
}


/*******************************************************************
 DirEnsureDeleteEx - removes an entire directory structure

*******************************************************************/
// Read only volume metadata at the actual native TEMP drive root. Do not
// log or traverse the temporary directory path itself. In the hosted fixture,
// path ancestry and volume serials are also independently verified.
static DWORD NativeTempDriveRelation(
    __in_z LPCWSTR wzTempDirectory,
    __in DWORD dwSourceVolumeSerial
    )
{
    LPCWSTR wzTemp = wzTempDirectory;
    WCHAR wzTempRoot[] = L"X:\\";
    WCHAR wzFileSystem[16] = { };
    DWORD dwTempSerial = 0;

    if (0 == wcsncmp(wzTemp, L"\\\\?\\", 4))
    {
        wzTemp += 4;
    }

    if (wcslen(wzTemp) < 3 ||
        !((wzTemp[0] >= L'A' && wzTemp[0] <= L'Z') || (wzTemp[0] >= L'a' && wzTemp[0] <= L'z')) ||
        L':' != wzTemp[1] || L'\\' != wzTemp[2])
    {
        return 0;
    }

    wzTempRoot[0] = wzTemp[0];
    if (DRIVE_FIXED == ::GetDriveTypeW(wzTempRoot) &&
        ::GetVolumeInformationW(wzTempRoot, NULL, 0, &dwTempSerial, NULL, NULL, wzFileSystem, countof(wzFileSystem)) &&
        0 == wcscmp(wzFileSystem, L"NTFS"))
    {
        return dwSourceVolumeSerial == dwTempSerial ? 1 : 2;
    }
    return 0;
}


// The public Win32 disposition API can unlink a mapped executable's name
// without copying it to a temporary path. Resolve at runtime for older OSes.
// Only use for the explicitly nominated cached bundle image after DeleteFileW.
static BOOL TryUnlinkRunningFile(
    __in_z LPCWSTR wzPath,
    __in_z LPCWSTR wzTempDirectory,
    __out BOOL* pfNativeTempDriveDiffers,
    __out DIR_RUNNING_UNLINK_DIAGNOSTIC* pDiagnostic
    )
{
    typedef DWORD (WINAPI* PFN_GETFINALPATHNAMEBYHANDLEW)(HANDLE, LPWSTR, DWORD, DWORD);
    typedef BOOL (WINAPI* PFN_SETFILEINFORMATIONBYHANDLE)(HANDLE, INT, LPVOID, DWORD);

    // FileDispositionInfoEx (21) uses FILE_DISPOSITION_INFO_EX, one DWORD.
    // Use its documented ABI because DUtil's older target headers may not expose it.
    const INT fileDispositionInfoEx = 21;
    DWORD dwDispositionFlags = 0x00000001 | 0x00000002; // DELETE | POSIX_SEMANTICS (no read-only override).
    BOOL fUnlinked = FALSE;
    HMODULE hKernel = ::GetModuleHandleW(L"kernel32.dll");
    PFN_GETFINALPATHNAMEBYHANDLEW pfnGetFinalPath = NULL;
    PFN_SETFILEINFORMATIONBYHANDLE pfnSetFileInformation = NULL;
    HANDLE hFile = INVALID_HANDLE_VALUE;
    BY_HANDLE_FILE_INFORMATION info = { };
    LPWSTR sczFinalPath = NULL;
    LPWSTR sczExpected = NULL;
    DWORD cch = 0;
    DWORD cchActual = 0;
    DWORD dwVolumeSerial = 0;
    WCHAR wzLocalRoot[] = L"X:\\";
    WCHAR wzFileSystem[16] = { };

    *pfNativeTempDriveDiffers = FALSE;

    if (!hKernel)
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_MODULE;
        pDiagnostic->dwWin32Error = ::GetLastError();
        goto LExit;
    }

    pfnGetFinalPath = reinterpret_cast<PFN_GETFINALPATHNAMEBYHANDLEW>(::GetProcAddress(hKernel, "GetFinalPathNameByHandleW"));
    if (!pfnGetFinalPath)
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_API;
        pDiagnostic->dwWin32Error = ::GetLastError();
        goto LExit;
    }
    pfnSetFileInformation = reinterpret_cast<PFN_SETFILEINFORMATIONBYHANDLE>(::GetProcAddress(hKernel, "SetFileInformationByHandle"));
    if (!pfnSetFileInformation)
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_API;
        pDiagnostic->dwWin32Error = ::GetLastError();
        goto LExit;
    }

    // Preserve the literal path (including case), only adding the extended
    // path prefix. Do not canonicalize away dots, spaces, or parent segments.
    // Restrict to a local DOS path, not a device or UNC path.
    if (FAILED(StrAllocString(&sczExpected, wzPath, 0)) ||
        FAILED(PathPrefix(&sczExpected, 0, PATH_PREFIX_SHORT_PATHS | PATH_PREFIX_EXPECT_FULLY_QUALIFIED)) ||
        wcslen(sczExpected) < 8 || 0 != wcsncmp(sczExpected, L"\\\\?\\", 4) ||
        !((sczExpected[4] >= L'A' && sczExpected[4] <= L'Z') ||
          (sczExpected[4] >= L'a' && sczExpected[4] <= L'z')) ||
        L':' != sczExpected[5] || L'\\' != sczExpected[6])
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_EXPECTED_PATH;
        goto LExit;
    }

    // Open the actual link, not the target of a final-component reparse point.
    // Pin the checked image against new write/delete opens until unlink is
    // complete; existing conflicting handles leave the old fallback available.
    hFile = ::CreateFileW(sczExpected, DELETE | FILE_READ_ATTRIBUTES,
                         FILE_SHARE_READ, NULL, OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (INVALID_HANDLE_VALUE == hFile)
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_OPEN;
        pDiagnostic->dwWin32Error = ::GetLastError();
        goto LExit;
    }
    if (FILE_TYPE_DISK != ::GetFileType(hFile))
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_FILE_TYPE;
        goto LExit;
    }
    if (!::GetFileInformationByHandle(hFile, &info))
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_FILE_INFO;
        pDiagnostic->dwWin32Error = ::GetLastError();
        goto LExit;
    }
    if (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_ATTRIBUTES;
        goto LExit;
    }
    if (1 != info.nNumberOfLinks)
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_LINK_COUNT;
        goto LExit;
    }

    // Compare the resolved path to reject unexpected parent junctions. This
    // check never authorizes a second path open, move, or ACL modification.
    cch = pfnGetFinalPath(hFile, NULL, 0, 0); // FILE_NAME_NORMALIZED | VOLUME_NAME_DOS
    if (!cch || cch > 32768)
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_FINAL_LENGTH;
        if (!cch)
        {
            pDiagnostic->dwWin32Error = ::GetLastError();
        }
        goto LExit;
    }
    if (FAILED(StrAlloc(&sczFinalPath, cch)))
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_FINAL_ALLOC;
        goto LExit;
    }

    cchActual = pfnGetFinalPath(hFile, sczFinalPath, cch, 0);
    if (!cchActual || cchActual >= cch)
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_FINAL_QUERY;
        if (!cchActual)
        {
            pDiagnostic->dwWin32Error = ::GetLastError();
        }
        goto LExit;
    }
    if (0 != wcscmp(sczExpected, sczFinalPath))
    {
        pDiagnostic->dwStage = 0 == _wcsicmp(sczExpected, sczFinalPath) ? DIR_RUNNING_UNLINK_FINAL_PATH_CASE_ONLY : DIR_RUNNING_UNLINK_FINAL_PATH;
        goto LExit;
    }

    // Limit the new path to local NTFS volumes. Reject network paths and
    // mount-point ambiguity rather than broadening the cleanup behavior.
    wzLocalRoot[0] = sczExpected[4];
    if (DRIVE_FIXED != ::GetDriveTypeW(wzLocalRoot))
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_DRIVE_TYPE;
        goto LExit;
    }
    if (!::GetVolumeInformationW(wzLocalRoot, NULL, 0, &dwVolumeSerial, NULL, NULL, wzFileSystem, countof(wzFileSystem)))
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_VOLUME_QUERY;
        pDiagnostic->dwWin32Error = ::GetLastError();
        goto LExit;
    }
    if (info.dwVolumeSerialNumber != dwVolumeSerial)
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_VOLUME_SERIAL;
        goto LExit;
    }
    if (0 != wcscmp(wzFileSystem, L"NTFS"))
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_FILESYSTEM;
        goto LExit;
    }

    // This read-only measurement is diagnostic, not permission to unlink.
    pDiagnostic->dwNativeTempRelation = NativeTempDriveRelation(wzTempDirectory, info.dwVolumeSerialNumber);

    // The existing ACL still controls DELETE access. POSIX semantics remove
    // this link on close while an already executing image can finish.
    if (pfnSetFileInformation(hFile, fileDispositionInfoEx, &dwDispositionFlags, static_cast<DWORD>(sizeof(dwDispositionFlags))))
    {
        fUnlinked = ::CloseHandle(hFile);
        hFile = INVALID_HANDLE_VALUE;
        if (fUnlinked)
        {
            pDiagnostic->dwStage = DIR_RUNNING_UNLINK_POSIX_OK;
            *pfNativeTempDriveDiffers = (2 == NativeTempDriveRelation(wzTempDirectory, info.dwVolumeSerialNumber));
        }
        else
        {
            pDiagnostic->dwStage = DIR_RUNNING_UNLINK_CLOSE;
            pDiagnostic->dwWin32Error = ::GetLastError();
        }
    }
    else
    {
        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_DISPOSITION;
        pDiagnostic->dwWin32Error = ::GetLastError();
    }

LExit:
    // Unsupported file systems/versions or denied access retain the historical
    // rename/reboot fallback (no new destination is ever constructed here).
    ReleaseFileHandle(hFile);
    ReleaseStr(sczExpected);
    ReleaseStr(sczFinalPath);
    return fUnlinked;
}


static HRESULT DirEnsureDeleteInternal(
    __in_z LPCWSTR wzPath,
    __in DWORD dwFlags,
    __in_opt LPCWSTR wzRunningFile,
    __out_opt BOOL* pfUnlinked,
    __out_opt BOOL* pfNativeTempDriveDiffers,
    __out_opt DIR_RUNNING_UNLINK_DIAGNOSTIC* pDiagnostic
    );

extern "C" HRESULT DAPI DirEnsureDeleteEx(
    __in_z LPCWSTR wzPath,
    __in DWORD dwFlags
    )
{
    return DirEnsureDeleteInternal(wzPath, dwFlags, NULL, NULL, NULL, NULL);
}


extern "C" HRESULT DAPI DirEnsureDeleteExWithRunningFile(
    __in_z LPCWSTR wzPath,
    __in DWORD dwFlags,
    __in_z LPCWSTR wzRunningFile,
    __out BOOL* pfUnlinked,
    __out BOOL* pfNativeTempDriveDiffers,
    __out DIR_RUNNING_UNLINK_DIAGNOSTIC* pDiagnostic
    )
{
    *pfUnlinked = FALSE;
    *pfNativeTempDriveDiffers = FALSE;
    ZeroMemory(pDiagnostic, sizeof(*pDiagnostic));
    return DirEnsureDeleteInternal(wzPath, dwFlags, wzRunningFile, pfUnlinked, pfNativeTempDriveDiffers, pDiagnostic);
}


static HRESULT DirEnsureDeleteInternal(
    __in_z LPCWSTR wzPath,
    __in DWORD dwFlags,
    __in_opt LPCWSTR wzRunningFile,
    __out_opt BOOL* pfUnlinked,
    __out_opt BOOL* pfNativeTempDriveDiffers,
    __out_opt DIR_RUNNING_UNLINK_DIAGNOSTIC* pDiagnostic
    )
{
    Assert(wzPath && *wzPath);

    HRESULT hr = S_OK;
    DWORD er = ERROR_SUCCESS;

    DWORD dwAttrib = 0;
    HANDLE hFind = INVALID_HANDLE_VALUE;
    LPWSTR sczDelete = NULL;
    WIN32_FIND_DATAW wfd = { };

    BOOL fDeleteFiles = (DIR_DELETE_FILES == (dwFlags & DIR_DELETE_FILES));
    BOOL fRecurse = (DIR_DELETE_RECURSE == (dwFlags & DIR_DELETE_RECURSE));
    BOOL fScheduleDelete = (DIR_DELETE_SCHEDULE == (dwFlags & DIR_DELETE_SCHEDULE));
    WCHAR wzSafeFileName[MAX_PATH + 1] = { };
    LPWSTR sczTempDirectory = NULL;
    LPWSTR sczTempPath = NULL;

    if (-1 == (dwAttrib = ::GetFileAttributesW(wzPath)))
    {
        DirExitWithPathLastError(hr, "Failed to get attributes for path: %ls", wzPath);

        ExitFunction1(hr = E_PATHNOTFOUND);
    }

    if (dwAttrib & FILE_ATTRIBUTE_DIRECTORY)
    {
        if (dwAttrib & FILE_ATTRIBUTE_READONLY)
        {
            if (!::SetFileAttributesW(wzPath, FILE_ATTRIBUTE_NORMAL))
            {
                DirExitWithPathLastError(hr, "Failed to remove read-only attribute from path: %ls", wzPath);

                ExitFunction1(hr = E_PATHNOTFOUND);
            }
        }

        // If we're deleting files and/or child directories loop through the contents of the directory, but skip junctions.
        if ((fDeleteFiles || fRecurse) && (0 == (dwAttrib & FILE_ATTRIBUTE_REPARSE_POINT)))
        {
            if (fScheduleDelete)
            {
                hr = PathGetTempPath(&sczTempDirectory, NULL);
                DirExitOnFailure(hr, "Failed to get temp directory.");
            }

            // Delete everything in this directory.
            hr = PathConcat(wzPath, L"*.*", &sczDelete);
            DirExitOnFailure(hr, "Failed to concat wild cards to string: %ls", wzPath);

            hFind = ::FindFirstFileW(sczDelete, &wfd);
            if (INVALID_HANDLE_VALUE == hFind)
            {
                DirExitWithLastError(hr, "failed to get first file in directory: %ls", wzPath);
            }

            do
            {
                // Skip the dot directories.
                if (L'.' == wfd.cFileName[0] && (L'\0' == wfd.cFileName[1] || (L'.' == wfd.cFileName[1] && L'\0' == wfd.cFileName[2])))
                {
                    continue;
                }

                // For extra safety and to silence OACR.
                hr = ::StringCchCopyNExW(wzSafeFileName, countof(wzSafeFileName), wfd.cFileName, countof(wfd.cFileName), NULL, NULL, STRSAFE_FILL_BEHIND_NULL | STRSAFE_NULL_ON_FAILURE);
                DirExitOnFailure(hr, "Failed to ensure file name was null terminated.");

                hr = PathConcat(wzPath, wzSafeFileName, &sczDelete);
                DirExitOnFailure(hr, "Failed to concat filename '%ls' to directory: %ls", wzSafeFileName, wzPath);

                if (fRecurse && wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                {
                    hr = PathBackslashTerminate(&sczDelete);
                    DirExitOnFailure(hr, "Failed to ensure path is backslash terminated: %ls", sczDelete);

                    hr = DirEnsureDeleteEx(sczDelete, dwFlags); // recursive call
                    if (FAILED(hr))
                    {
                        // if we failed to delete a subdirectory, keep trying to finish any remaining files
                        if (E_PATHNOTFOUND != hr)
                        {
                            ExitTraceSource(DUTIL_SOURCE_DIRUTIL, hr, "Failed to delete subdirectory; continuing: %ls", sczDelete);
                        }
                        hr = S_OK;
                    }
                }
                else if (fDeleteFiles)  // this is a file, just delete it
                {
                    if (wfd.dwFileAttributes & FILE_ATTRIBUTE_READONLY || wfd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN || wfd.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM)
                    {
                        if (!::SetFileAttributesW(sczDelete, FILE_ATTRIBUTE_NORMAL))
                        {
                            DirExitWithPathLastError(hr, "Failed to remove attributes from file: %ls", sczDelete);
                            continue;
                        }
                    }

                    // Record a nominated basename match without authorizing
                    // alternate spelling, casing, or a second path open.
                    BOOL fExactRunningFile = wzRunningFile && 0 == wcscmp(wzRunningFile, sczDelete);
                    LPCWSTR wzNominatedName = wzRunningFile ? wcsrchr(wzRunningFile, L'\\') : NULL;
                    if (pDiagnostic && DIR_RUNNING_UNLINK_NOT_OBSERVED == pDiagnostic->dwStage && !fExactRunningFile && wzNominatedName &&
                        0 == _wcsicmp(wzNominatedName + 1, wzSafeFileName))
                    {
                        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_NOMINATED_BASENAME_ONLY;
                    }

                    if (!::DeleteFileW(sczDelete))
                    {
                        if (fScheduleDelete)
                        {
                            if (pDiagnostic && fExactRunningFile)
                            {
                                pDiagnostic->dwInitialDeleteError = ::GetLastError();
                            }
                            // The exact nominated direct-child image may use
                            // modern unlink. Recursive calls do not opt in.
                            if (wzRunningFile && pfUnlinked && pfNativeTempDriveDiffers && pDiagnostic &&
                                fExactRunningFile &&
                                TryUnlinkRunningFile(sczDelete, sczTempDirectory, pfNativeTempDriveDiffers, pDiagnostic))
                            {
                                *pfUnlinked = TRUE;
                                continue;
                            }

                            hr = PathGetTempFileName(sczTempDirectory, L"DEL", 0, &sczTempPath);
                            DirExitOnFailure(hr, "Failed to get temp file to move to.");

                            // Try to move the file to the temp directory then schedule for delete,
                            // otherwise just schedule for delete.
                            if (::MoveFileExW(sczDelete, sczTempPath, MOVEFILE_REPLACE_EXISTING))
                            {
                                ::MoveFileExW(sczTempPath, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
                            }
                            else
                            {
                                ::MoveFileExW(sczDelete, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
                            }
                        }
                        else
                        {
                            DirExitWithPathLastError(hr, "Failed to delete file: %ls", sczDelete);
                        }
                    }
                    else if (pDiagnostic && fExactRunningFile)
                    {
                        pDiagnostic->dwStage = DIR_RUNNING_UNLINK_DIRECT_DELETE_OK;
                    }
                }
            } while (::FindNextFileW(hFind, &wfd));

            er = ::GetLastError();
            if (ERROR_NO_MORE_FILES == er)
            {
                hr = S_OK;
            }
            else
            {
                DirExitWithLastError(hr, "Failed while looping through files in directory: %ls", wzPath);
            }
        }

        if (!::RemoveDirectoryW(wzPath))
        {
            hr = HRESULT_FROM_WIN32(::GetLastError());
            if (HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION) == hr && fScheduleDelete)
            {
                if (::MoveFileExW(wzPath, NULL, MOVEFILE_DELAY_UNTIL_REBOOT))
                {
                    hr = S_OK;
                }
            }

            if (E_PATHNOTFOUND == hr || E_FILENOTFOUND == hr)
            {
                ExitFunction1(hr = E_PATHNOTFOUND);
            }
            else if (HRESULT_FROM_WIN32(ERROR_DIR_NOT_EMPTY) == hr && !fDeleteFiles && !fRecurse)
            {
                ExitFunction();
            }

            DirExitOnRootFailure(hr, "Failed to remove directory: %ls", wzPath);
        }
    }
    else
    {
        DirExitWithRootFailure(hr, E_UNEXPECTED, "Directory delete cannot delete file: %ls", wzPath);
    }

    Assert(S_OK == hr);

LExit:
    ReleaseFileFindHandle(hFind);
    ReleaseStr(sczDelete);
    ReleaseStr(sczTempDirectory);
    ReleaseStr(sczTempPath);

    return hr;
}


/*******************************************************************
DirDeleteEmptyDirectoriesToRoot - removes an empty directory and as many
                                  of its parents as possible.

 Returns: count of directories deleted.
*******************************************************************/
extern "C" DWORD DAPI DirDeleteEmptyDirectoriesToRoot(
    __in_z LPCWSTR wzPath,
    __in DWORD /*dwFlags*/
    )
{
    HRESULT hr = S_OK;
    DWORD cDeletedDirs = 0;
    LPWSTR sczPath = NULL;
    LPCWSTR wzPastRoot = NULL;
    SIZE_T cchRoot = 0;

    // Make sure the path is normalized and prefixed.
    hr = PathExpand(&sczPath, wzPath, PATH_EXPAND_FULLPATH);
    DirExitOnFailure(hr, "Failed to get full path for: %ls", wzPath);

    wzPastRoot = PathSkipPastRoot(sczPath, NULL, NULL, NULL);
    DirExitOnNull(wzPastRoot, hr, E_INVALIDARG, "Full path was not rooted: %ls", sczPath);

    cchRoot = wzPastRoot - sczPath;

    while (sczPath && sczPath[cchRoot] && ::RemoveDirectoryW(sczPath))
    {
        ++cDeletedDirs;

        hr = PathGetParentPath(sczPath, &sczPath, &cchRoot);
        DirExitOnFailure(hr, "Failed to get parent directory for path: %ls", sczPath);
    }

LExit:
    ReleaseStr(sczPath);

    return cDeletedDirs;
}


/*******************************************************************
 DirGetCurrent - gets the current directory.

*******************************************************************/
extern "C" HRESULT DAPI DirGetCurrent(
    __deref_out_z LPWSTR* psczCurrentDirectory,
    __out_opt SIZE_T* pcch
    )
{
    Assert(psczCurrentDirectory);

    HRESULT hr = S_OK;
    SIZE_T cchMax = 0;
    DWORD cch = 0;
    DWORD cchBuffer = 0;
    DWORD dwAttempts = 0;
    const DWORD dwMaxAttempts = 10;

    if (*psczCurrentDirectory)
    {
        hr = StrMaxLength(*psczCurrentDirectory, &cchMax);
        DirExitOnFailure(hr, "Failed to get max length of input buffer.");

        cchBuffer = (DWORD)min(DWORD_MAX, cchMax);
    }
    else
    {
        cchBuffer = MAX_PATH + 1;

        hr = StrAlloc(psczCurrentDirectory, cchBuffer);
        DirExitOnFailure(hr, "Failed to allocate space for current directory.");
    }

    for (; dwAttempts < dwMaxAttempts; ++dwAttempts)
    {
        cch = ::GetCurrentDirectoryW(cchBuffer, *psczCurrentDirectory);
        DirExitOnNullWithLastError(cch, hr, "Failed to get current directory.");

        if (cch < cchBuffer)
        {
            break;
        }

        hr = StrAlloc(psczCurrentDirectory, cch);
        DirExitOnFailure(hr, "Failed to reallocate space for current directory.");

        cchBuffer = cch;
    }

    if (dwMaxAttempts == dwAttempts)
    {
        DirExitWithRootFailure(hr, E_INSUFFICIENT_BUFFER, "GetCurrentDirectoryW results never converged.");
    }

    if (pcch)
    {
        *pcch = cch;
    }

LExit:
    return hr;
}


/*******************************************************************
 DirSetCurrent - sets the current directory.

*******************************************************************/
extern "C" HRESULT DAPI DirSetCurrent(
    __in_z LPCWSTR wzDirectory
    )
{
    HRESULT hr = S_OK;

    if (!::SetCurrentDirectoryW(wzDirectory))
    {
        DirExitWithLastError(hr, "Failed to set current directory to: %ls", wzDirectory);
    }

LExit:
    return hr;
}
