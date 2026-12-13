*******************
LwMQ File Functions
*******************

``LmqCleanupFiles()`` deletes files that match name and age filters.
Options control subfolder traversal, deletion errors, and run time.
Optional statistics report the work completed.

By default, cleanup does not follow or remove subfolder links to other
locations, such as directory junctions, directory symbolic links, or volume
mount points. Their targets can be outside the cleanup path.
``LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS`` makes cleanup follow these links.
Pass this flag explicitly. The aggregate flags do not include it.

If the root path itself is a link, the function follows it. File symbolic
links are deleted as links; their target files are not deleted.

Header File
===========

.. code:: cpp

   #include <api-lwmq-files.h>

Binaries
========

.. code:: cpp

   api-lwmq-files-1-0.dll

Dependencies
============

.. code:: cpp

   api-lwmq-time-1-0.dll

Overview
========

Types
-----

.. code:: cpp

   typedef struct _LMQ_CLEANUPFILES_STATS
   {
      UINT64 FilesRemovedSizeBytes;
      UINT32 FilesConsidered;
      UINT32 FilesRemoved;
      UINT32 FoldersVisited;
      UINT32 FoldersRemoved;
      UINT32 ElapsedTimeMs;
   }
   LMQ_CLEANUPFILES_STATS, *PLMQ_CLEANUPFILES_STATS;

``FilesConsidered`` counts every file that the directory search returns,
before the age and name checks. With one file specification and no
recursion, the file system applies the specification during the search,
so only the files that match are counted. ``FoldersVisited`` and
``FoldersRemoved`` include the root folder.

Constants
---------

.. code:: cpp

   #define LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS           0x00000001
   #define LMQ_CLEANUPFILES_DELETE_READONLY_FILES        0x00000002
   #define LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS      0x00000004
   #define LMQ_CLEANUPFILES_DELETE_SUBFOLDERS_LEFT_EMPTY 0x00000008
   #define LMQ_CLEANUPFILES_DELETE_ROOT_FOLDER_IF_EMPTY  0x00000010
   #define LMQ_CLEANUPFILES_ALSO_AGE_FOLDERS             0x00000020
   #define LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS        0x00000040  // Opt-in only, not part of any aggregate.

   #define LMQ_CLEANUPFILES_IGNORE_FILE_DELETION_ERRORS  0x00000100
   #define LMQ_CLEANUPFILES_IGNORE_FOLDER_ACCESS_ERRORS  0x00000200

   #define LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING     (LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS | \
                                                         LMQ_CLEANUPFILES_DELETE_READONLY_FILES | \
                                                         LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS | \
                                                         LMQ_CLEANUPFILES_DELETE_ROOT_FOLDER_IF_EMPTY | \
                                                         LMQ_CLEANUPFILES_IGNORE_FILE_DELETION_ERRORS | \
                                                         LMQ_CLEANUPFILES_IGNORE_FOLDER_ACCESS_ERRORS)

   #define LMQ_CLEANUPFILES_DEFAULT                     (LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS | \
                                                         LMQ_CLEANUPFILES_DELETE_READONLY_FILES | \
                                                         LMQ_CLEANUPFILES_DELETE_SUBFOLDERS_LEFT_EMPTY | \
                                                         LMQ_CLEANUPFILES_IGNORE_FILE_DELETION_ERRORS | \
                                                         LMQ_CLEANUPFILES_IGNORE_FOLDER_ACCESS_ERRORS)

Functions
---------

.. code:: cpp

   LMQAPI
   LmqCleanupFiles (
      PCWSTR Path,
      PCWSTR FileSpecList,
      UINT64 MinimumAge,
      DWORD Flags,
      const UINT32 TimeoutMs,
      PLMQ_CLEANUPFILES_STATS Stats
      );

Details
=======

.. c:function:: LMQAPI LmqCleanupFiles(PCWSTR Path, PCWSTR FileSpecList, UINT64 MinimumAge, DWORD Flags, const UINT32 TimeoutMs, PLMQ_CLEANUPFILES_STATS Stats);

    Deletes matching files. Options select subfolder traversal and the
    removal of empty folders. The function supports extended-length paths.

   :param Path: The path to the folder to clean up. The path must exist and cannot contain wildcards.

   :param FileSpecList: An optional DOS file specification. If null, all files match. Use one specification such as L"*.tmp", or a semicolon-separated list such as L"*.tmp;*.mdmp;abc_????.log". A specification names files in Path. It must not contain a path separator (\\, / or :). A separator returns E_INVALIDARG.

   :param MinimumAge: The minimum time since the last write, in 100-nanosecond units ("clunks" or NT Time), for a file to be deleted. If zero, all files are considered.

   :param Flags: Controls cleanup behavior. Supported flags:

                         LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS
                         LMQ_CLEANUPFILES_DELETE_READONLY_FILES
                         LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS
                         LMQ_CLEANUPFILES_DELETE_SUBFOLDERS_LEFT_EMPTY
                         LMQ_CLEANUPFILES_DELETE_ROOT_FOLDER_IF_EMPTY
                         LMQ_CLEANUPFILES_ALSO_AGE_FOLDERS
                         LMQ_CLEANUPFILES_IGNORE_FILE_DELETION_ERRORS
                         LMQ_CLEANUPFILES_IGNORE_FOLDER_ACCESS_ERRORS

                     Aggregate flags:

                         LMQ_CLEANUPFILES_DEFAULT
                         LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING

                     Opt-in flag; pass it explicitly:

                         LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS

                     By default, cleanup leaves subfolder links to other locations in place and does not follow them. This includes directory junctions, directory symbolic links, and volume mount points. A folder containing such a link is not empty. Other reparse-point folders, such as cloud placeholders, are handled as regular subfolders. File symbolic links are deleted as links when they match the filters; their target files are not deleted. If Path itself is a link, cleanup follows it.

                     With LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS, cleanup follows subfolder links. Matching files in their targets can be deleted even outside Path. The link itself is removed according to the folder-deletion options.

                     With LMQ_CLEANUPFILES_ALSO_AGE_FOLDERS, the age of a folder is the last write time of the folder itself. This applies to the root folder too, for all file specifications.

   :param TimeoutMs: The maximum run time of the function, in milliseconds. Pass INFINITE to disable the timeout. When the time runs out, the function returns HRESULT_FROM_WIN32(WAIT_TIMEOUT). A value of zero returns HRESULT_FROM_WIN32(WAIT_TIMEOUT) before any work.

   :param Stats: Optional pointer to an LMQ_CLEANUPFILES_STATS structure. When the function fails, the structure holds the counts of the work done before the failure.

   The function returns these values:

   - S_OK on success.
   - E_INVALIDARG for unknown flags.
   - E_INVALIDARG for LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS together with LMQ_CLEANUPFILES_DELETE_SUBFOLDERS_LEFT_EMPTY.
   - E_INVALIDARG for LMQ_CLEANUPFILES_ALSO_AGE_FOLDERS without a folder deletion flag.
   - E_INVALIDARG for an empty Path, or a Path that is "." or starts with ".." or ".\\".
   - E_INVALIDARG for a path separator in FileSpecList.
   - HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND) if Path does not exist.
   - HRESULT_FROM_WIN32(ERROR_STACK_OVERFLOW) if the folder tree is too deep for the stack of the calling thread.
   - An HRESULT value for other file system errors.

   .. important:: The function deletes files with the access rights of the caller. When a privileged caller cleans a folder tree, principals with fewer rights must not have write access to that tree.

.. code:: cpp

   //
   // Delete the *.tmp and *.dmp files older than 7 days.
   //

   LMQ_CLEANUPFILES_STATS Stats;

   HRESULT hr = LmqCleanupFiles(L"C:\\ProgramData\\Contoso\\Temp",
                                L"*.tmp;*.dmp",
                                7ULL * 24 * 60 * 60 * 10000000, // 100-ns units.
                                LMQ_CLEANUPFILES_DEFAULT,
                                60000, // At most 1 minute.
                                &Stats);

File Size and Hashing
=====================

.. c:type:: LMQ_CLEANUPFILES_STATS

.. c:type:: PLMQ_CLEANUPFILES_STATS

   Cleanup counters and a pointer to them. The fields are listed under Types.

.. c:function:: LMQAPI LmqGetFileSizeBytes(PCWSTR FileName, PULONGLONG FileSizeBytes)

   Gets the size of a file in bytes. ``FileName`` is a null-terminated path.
   On success, ``FileSizeBytes`` receives the size. The function returns
   ``S_OK`` or an applicable file I/O error as an ``HRESULT``.

   For a file symbolic link, the function follows the link and returns the
   size of the target file.

.. code:: cpp

   ULONGLONG FileSizeBytes;

   HRESULT hr = LmqGetFileSizeBytes(L"C:\\ProgramData\\Contoso\\orders.db",
                                    &FileSizeBytes);

.. c:function:: LMQAPI LmqHashFile(PCWSTR FileName, HCRYPTPROV Provider, ALG_ID AlgID, PBYTE Hash, PUINT32 HashLength, ULONGLONG* FileSizeBytes)

   Hashes the contents of a file.

   :param FileName: Null-terminated path of the file to hash.
   :param Provider: CryptoAPI provider for a cryptographic hash. Select a
      provider that supports ``AlgID``. The checksum algorithms below
      ignore this parameter.
   :param AlgID: A supported CryptoAPI hash algorithm, such as
      ``CALG_SHA_256``, or ``CALG_CRC32C``, ``CALG_ZIPCRC``, or ``CALG_ADLER``.
   :param Hash: Caller-owned output buffer.
   :param HashLength: On input, the buffer capacity in bytes. On success,
      the number of bytes written. Check the return code before using them.
   :param FileSizeBytes: Optional output for the file size in bytes.
   :returns: ``S_OK`` or an applicable error as an ``HRESULT``.

   CRC-32C, ZIP CRC-32, and Adler-32 produce four-byte checksums. Checksums
   detect accidental changes. Use a cryptographic authentication construction
   when the application must verify the sender or deliberate changes.

   An empty file returns
   ``HRESULT_FROM_WIN32(ERROR_FILE_INVALID)``.

   The function writes the four bytes of a checksum in big-endian order: the
   most significant byte first.

   If the buffer is too small, the function returns
   ``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)`` and sets ``HashLength``
   to the necessary size. It does this before it reads the file.

   For a file symbolic link, the function follows the link and hashes the
   target file.

.. code:: cpp

   BYTE Hash[32]; // SHA-256.
   UINT32 HashLength = sizeof(Hash);
   ULONGLONG FileSizeBytes;

   HRESULT hr = LmqHashFile(L"C:\\ProgramData\\Contoso\\orders.db",
                            Provider, // From CryptAcquireContext().
                            CALG_SHA_256,
                            Hash,
                            &HashLength,
                            &FileSizeBytes);

.. seealso::

   * :doc:`../../guide/tutorial-files`
     for a worked example of cleanup, file size, and hashing.
   * :doc:`../hashing`
     for computing checksums and authentication values over bytes in memory.
