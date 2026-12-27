#pragma once
// Copyright (c) .NET Foundation and contributors. All rights reserved. Licensed under the Microsoft Reciprocal License. See LICENSE.TXT file in the project root for full license information.


typedef enum DIR_DELETE
{
    DIR_DELETE_FILES = 1,
    DIR_DELETE_RECURSE = 2,
    DIR_DELETE_SCHEDULE = 4,
} DIR_DELETE;

#ifdef __cplusplus
extern "C" {
#endif

BOOL DAPI DirExists(
    __in_z LPCWSTR wzPath, 
    __out_opt DWORD *pdwAttributes
    );

HRESULT DAPI DirCreateTempPath(
    __in_z LPCWSTR wzPrefix,
    __out_opt LPWSTR* psczTempFile
    );

HRESULT DAPI DirEnsureExists(
    __in_z LPCWSTR wzPath, 
    __in_opt LPSECURITY_ATTRIBUTES psa
    );

HRESULT DAPI DirEnsureDelete(
    __in_z LPCWSTR wzPath,
    __in BOOL fDeleteFiles,
    __in BOOL fRecurse
    );

HRESULT DAPI DirEnsureDeleteEx(
    __in_z LPCWSTR wzPath,
    __in DWORD dwFlags
    );

// Numeric diagnostics for the guarded running-file attempt. These do not
// authorize cleanup or change the existing fallback.
typedef enum DIR_RUNNING_UNLINK_STAGE
{
    DIR_RUNNING_UNLINK_NOT_OBSERVED = 0,
    DIR_RUNNING_UNLINK_NOMINATED_BASENAME_ONLY = 1,
    DIR_RUNNING_UNLINK_DIRECT_DELETE_OK = 2,
    DIR_RUNNING_UNLINK_MODULE = 3,
    DIR_RUNNING_UNLINK_API = 4,
    DIR_RUNNING_UNLINK_EXPECTED_PATH = 5,
    DIR_RUNNING_UNLINK_OPEN = 6,
    DIR_RUNNING_UNLINK_FILE_TYPE = 7,
    DIR_RUNNING_UNLINK_FILE_INFO = 8,
    DIR_RUNNING_UNLINK_ATTRIBUTES = 9,
    DIR_RUNNING_UNLINK_LINK_COUNT = 10,
    DIR_RUNNING_UNLINK_FINAL_LENGTH = 11,
    DIR_RUNNING_UNLINK_FINAL_ALLOC = 12,
    DIR_RUNNING_UNLINK_FINAL_QUERY = 13,
    DIR_RUNNING_UNLINK_FINAL_PATH = 14,
    DIR_RUNNING_UNLINK_DRIVE_TYPE = 15,
    DIR_RUNNING_UNLINK_VOLUME_QUERY = 16,
    DIR_RUNNING_UNLINK_VOLUME_SERIAL = 17,
    DIR_RUNNING_UNLINK_FILESYSTEM = 18,
    DIR_RUNNING_UNLINK_DISPOSITION = 19,
    DIR_RUNNING_UNLINK_CLOSE = 20,
    DIR_RUNNING_UNLINK_POSIX_OK = 21,
    DIR_RUNNING_UNLINK_FINAL_PATH_CASE_ONLY = 22,
} DIR_RUNNING_UNLINK_STAGE;

typedef struct DIR_RUNNING_UNLINK_DIAGNOSTIC
{
    DWORD dwStage;
    DWORD dwWin32Error;
    DWORD dwInitialDeleteError;
    DWORD dwNativeTempRelation; // 0 unknown, 1 same volume, 2 distinct volume.
} DIR_RUNNING_UNLINK_DIAGNOSTIC;

// Same deletion contract, with a modern unlink fallback for one exact
// direct-child cached running file.
HRESULT DAPI DirEnsureDeleteExWithRunningFile(
    __in_z LPCWSTR wzPath,
    __in DWORD dwFlags,
    __in_z LPCWSTR wzRunningFile,
    __out BOOL* pfUnlinked,
    __out BOOL* pfNativeTempDriveDiffers,
    __out DIR_RUNNING_UNLINK_DIAGNOSTIC* pDiagnostic
    );

DWORD DAPI DirDeleteEmptyDirectoriesToRoot(
    __in_z LPCWSTR wzPath,
    __in DWORD dwFlags
    );

HRESULT DAPI DirGetCurrent(
    __deref_out_z LPWSTR* psczCurrentDirectory,
    __out_opt SIZE_T* pcch
    );

HRESULT DAPI DirSetCurrent(
    __in_z LPCWSTR wzDirectory
    );

#ifdef __cplusplus
}
#endif

