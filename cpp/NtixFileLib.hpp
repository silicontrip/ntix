#ifndef NTIX_FILE_HPP
#define NTIX_FILE_HPP

#include <string>
#include <vector>
#include <unordered_map>

#include "NtixCoreLib.hpp"
#include "NtixLoader.hpp"
#include "nstring.hpp"
#include "npath.hpp"

#include <windows.h> // For HANDLE, NTSTATUS, etc.
#include <winternl.h>

#define IOCTL_MOUNTMGR_QUERY_POINTS  0x006D0008
#define IOCTL_NSI_PROXY_EXECUTE_OPERATION 0x0012001B

// The specific module GUID used by the TCP protocol provider driver inside the kernel
const GUID NSI_TCP_MODULE_GUID = { 0xEB047A03, 0xB1F9, 0x472F, { 0xA7, 0x2E, 0x93, 0x4D, 0xEC, 0xC5, 0x36, 0xC9 } };

// Structure definitions representing the internal tracking classes
enum NSI_STRUCT_TYPE {
	NSI_STRUCT_TCP_ALL = 3 // Tells the provider to return full tracking tables (including PIDs)
};

// \Device\Tcp
// \Device\Nsi

typedef struct _NSI_PROXY_QUERY_PARAMETERS {
	ULONG_PTR Unknown1;
	ULONG_PTR Unknown2;
	GUID ModuleId;              // Pass NSI_TCP_MODULE_GUID
	ULONG StructType;           // Pass NSI_STRUCT_TYPE entry (3)
	ULONG Unknown3;
	ULONG Unknown4;
	PVOID QueryOutputBuffer;    // Pointer to destination table array receiving socket data
	SIZE_T OutputBufferSize;    // Allocation size for table array response mapping
	PVOID QueryOutputBuffer2;
	SIZE_T OutputBufferSize2;
	PVOID QueryOutputBuffer3;   // Array containing connection tracking statistics
	SIZE_T OutputBufferSize3;
	PVOID PidTableBuffer;       // Pointer to destination array receiving target PIDs mapping
	SIZE_T PidTableBufferSize;  // Allocation size of the PID tracker destination
} NSI_PROXY_QUERY_PARAMETERS;

typedef struct _MOUNTMGR_MOUNT_POINT {
  ULONG  SymbolicLinkNameOffset;
  USHORT SymbolicLinkNameLength;
  USHORT Reserved1;
  ULONG  UniqueIdOffset;
  USHORT UniqueIdLength;
  USHORT Reserved2;
  ULONG  DeviceNameOffset;
  USHORT DeviceNameLength;
  USHORT Reserved3;
} MOUNTMGR_MOUNT_POINT, *PMOUNTMGR_MOUNT_POINT;

typedef struct _REPARSE_DATA_BUFFER {
	ULONG ReparseTag;
	USHORT ReparseDataLength;
	USHORT Reserved;
	union {
		struct {
			USHORT SubstituteNameOffset;
			USHORT SubstituteNameLength;
			USHORT PrintNameOffset;
			USHORT PrintNameLength;
			ULONG Flags;
			WCHAR PathBuffer[1];
		} SymbolicLinkReparseBuffer;
		struct {
			USHORT SubstituteNameOffset;
			USHORT SubstituteNameLength;
			USHORT PrintNameOffset;
			USHORT PrintNameLength;
			WCHAR PathBuffer[1];
		} MountPointReparseBuffer;
		struct {
			UCHAR DataBuffer[1];
		} GenericReparseBuffer;
	};
} REPARSE_DATA_BUFFER;

// winternl.h's FILE_INFORMATION_CLASS skips 47; the struct is only in ddk/wdm.h
const ULONG FileProcessIdsUsingFileInformation = 47;
// FILE_DISPOSITION_INFO_EX and its flags come from winbase.h; only the class is missing
const ULONG FileDispositionInformationEx = 64;
// FileLinkInformation is in winternl.h as FileLinkInformation = 11
// FileStreamInformation is not in winternl.h
// const ULONG FileStreamInformation = 22;

/*
typedef struct _FILE_STREAM_INFORMATION {
    ULONG NextEntryOffset;
    ULONG StreamNameLength;        // bytes, not chars
    LARGE_INTEGER StreamSize;
    LARGE_INTEGER StreamAllocationSize;
    WCHAR StreamName[1];
} FILE_STREAM_INFORMATION;
*/

typedef struct _FILE_PROCESS_IDS_USING_FILE_INFORMATION {
	ULONG NumberOfProcessIdsInList;
	ULONG_PTR ProcessIdList[1];
} FILE_PROCESS_IDS_USING_FILE_INFORMATION;

typedef struct _MOUNTMGR_MOUNT_POINTS {
  ULONG                Size;
  ULONG                NumberOfMountPoints;
  MOUNTMGR_MOUNT_POINT MountPoints[1];
} MOUNTMGR_MOUNT_POINTS, *PMOUNTMGR_MOUNT_POINTS;

#define NTDLL_FILE_EXPORTS \
	X(NtClose, NTSTATUS, (HANDLE)) \
	X(NtCreateFile, NTSTATUS, (PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG)) \
	X(NtQueryDirectoryFile, NTSTATUS, (HANDLE, HANDLE, PVOID, PVOID, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG, BOOLEAN, PUNICODE_STRING, BOOLEAN)) \
	X(NtDeviceIoControlFile, NTSTATUS, (HANDLE, HANDLE, PVOID, PVOID, PIO_STATUS_BLOCK, ULONG, PVOID, ULONG, PVOID, ULONG)) \
	X(NtFsControlFile, NTSTATUS, (HANDLE, HANDLE, PVOID, PVOID, PIO_STATUS_BLOCK, ULONG, PVOID, ULONG, PVOID, ULONG)) \
	X(NtSetInformationFile, NTSTATUS, (HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG)) \
	X(NtQueryInformationFile, NTSTATUS, (HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG)) \
	X(NtQueryVolumeInformationFile, NTSTATUS, (HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG)) \
	X(NtReadFile, NTSTATUS, (HANDLE, HANDLE, PVOID, PVOID, PIO_STATUS_BLOCK, PVOID, ULONG, PLARGE_INTEGER, PULONG)) \
	X(NtWriteFile, NTSTATUS, (HANDLE, HANDLE, PVOID, PVOID, PIO_STATUS_BLOCK, PVOID, ULONG, PLARGE_INTEGER, PULONG)) \
	X(NtQueryEaFile, NTSTATUS, (HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, BOOLEAN, PVOID, ULONG, PULONG, BOOLEAN)) \
	X(NtSetEaFile, NTSTATUS, (HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG))

#define X(name, ret, args) typedef ret (NTAPI *_##name##_t) args;
NTDLL_FILE_EXPORTS
#undef X

namespace ntix {

class npath;

struct reparse_info {
    std::vector<BYTE> raw;
    REPARSE_DATA_BUFFER*       rdb()       { return reinterpret_cast<REPARSE_DATA_BUFFER*>(raw.data()); }
    const REPARSE_DATA_BUFFER* rdb() const { return reinterpret_cast<const REPARSE_DATA_BUFFER*>(raw.data()); }
    ULONG tag() const { return rdb()->ReparseTag; }
    nstring sub_name() const;
    nstring print_name() const;
};

struct fs_info {
    std::vector<BYTE> raw;
    FILE_FS_ATTRIBUTE_INFORMATION* ffai() { return reinterpret_cast<FILE_FS_ATTRIBUTE_INFORMATION*>(raw.data()); }
    const FILE_FS_ATTRIBUTE_INFORMATION* ffai() const { return reinterpret_cast<const FILE_FS_ATTRIBUTE_INFORMATION*>(raw.data()); }
    ULONG attr() const { return ffai()->FileSystemAttributes; }
    LONG maxlen() const { return ffai()->MaximumComponentNameLength; }
    nstring name() const { return nstring(ffai()->FileSystemName, ffai()->FileSystemNameLength); };
};

struct ea_info {
    std::vector<BYTE> raw;
    const FILE_FULL_EA_INFORMATION* begin() const { return reinterpret_cast<const FILE_FULL_EA_INFORMATION*>(raw.data()); }
};

struct ads_entry {
    nstring name;     // full stream token e.g. :foo:$DATA
    LONGLONG size;
    LONGLONG asize;
};

struct ads_info {
    std::vector<BYTE> raw;
    FILE_STREAM_INFORMATION*       fsi()       { return reinterpret_cast<FILE_STREAM_INFORMATION*>(raw.data()); }
    const FILE_STREAM_INFORMATION* fsi() const { return reinterpret_cast<const FILE_STREAM_INFORMATION*>(raw.data()); }
    std::vector<ads_entry> entries() const;
};

struct file_attrs {       // everything a handle can answer cheaply
    LONGLONG ctime, atime, wtime, mtime;
    LONGLONG size, asize;
    ULONG attrib;
};

struct file_directory_info : file_attrs {   // adds name for directory-listing context
    nstring name;
};

	class NtixFileLib {
	private:

#define X(name, ret, args) _##name##_t _##name = nullptr;
NTDLL_FILE_EXPORTS
#undef X

		NtixFileLib();  // no one else can create one
		~NtixFileLib(); // prevent accidental deletion

		static NtixFileLib* ptr;

		// NTSTATUS close_(HANDLE h) const;
		NTSTATUS create(PHANDLE FileHandle, ACCESS_MASK DesiredAccess,
			POBJECT_ATTRIBUTES ObjectAttributes, PIO_STATUS_BLOCK IoStatusBlock,
			PLARGE_INTEGER AllocationSize, ULONG FileAttributes, ULONG ShareAccess,
			ULONG CreateDisposition,ULONG CreateOptions, PVOID EaBuffer,
			ULONG EaLength) const;

		NTSTATUS query_directory(HANDLE hDir, PVOID buffer, ULONG bufferLength,
			ULONG infoClass, BOOLEAN restartScan, PULONG pReturnLength) const;

		//NTSTATUS device_ioctl_file(HANDLE FileHandle, PIO_STATUS_BLOCK IoStatusBlock,
		//	ULONG IoControlCode, PVOID InputBuffer, ULONG InputBufferLength,
		//	PVOID OutputBuffer, ULONG OutputBufferLength) const;

		NTSTATUS fscontrol(HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext,
			PIO_STATUS_BLOCK IoStatusBlock, ULONG FsControlCode,
			PVOID InputBuffer, ULONG InputBufferLength, PVOID OutputBuffer,
			ULONG OutputBufferLength) const;

		NTSTATUS set_information(HANDLE FileHandle, PIO_STATUS_BLOCK IoStatusBlock,
			PVOID FileInformation, ULONG Length, ULONG FileInformationClass) const;

		NTSTATUS query_information(HANDLE FileHandle, PIO_STATUS_BLOCK IoStatusBlock,
			PVOID FileInformation, ULONG Length, ULONG FileInformationClass) const;

		NTSTATUS query_volume(HANDLE FileHandle, PIO_STATUS_BLOCK IoStatusBlock,
			PVOID FsInformation, ULONG Length, ULONG FsInformationClass) const;

		NTSTATUS device_ioctl(HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext,
			PIO_STATUS_BLOCK IoStatusBlock, ULONG IoControlCode,
			PVOID InputBuffer, ULONG InputBufferLength, PVOID OutputBuffer,
			ULONG OutputBufferLength) const;

		NTSTATUS read(HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext,
			PIO_STATUS_BLOCK IoStatusBlock, PVOID Buffer, ULONG Length, PLARGE_INTEGER ByteOffset,
			PULONG Key) const;

		NTSTATUS write(HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext,
			PIO_STATUS_BLOCK IoStatusBlock, PVOID Buffer, ULONG Length, PLARGE_INTEGER ByteOffset,
			PULONG Key) const;

		NTSTATUS query_ea(HANDLE FileHandle, PIO_STATUS_BLOCK IoStatusBlock, PVOID Buffer,
			ULONG Length, BOOLEAN ReturnSingleEntry, PVOID EaList, ULONG EaListLength,
			PULONG EaIndex, BOOLEAN RestartScan) const;

		NTSTATUS set_ea(HANDLE FileHandle, PIO_STATUS_BLOCK IoStatusBlock, PVOID Buffer,
			ULONG Length) const;

	public:
		static NtixFileLib* get_instance();

		NtixFileLib(const NtixFileLib&) = delete;
		NtixFileLib(NtixFileLib&&) = delete;
		NtixFileLib& operator=(const NtixFileLib&) = delete;
		NtixFileLib& operator=(NtixFileLib&&) = delete;

// 1. What you want to do — DesiredAccess
// GENERIC_READ / GENERIC_WRITE
// FILE_READ_DATA, FILE_WRITE_DATA, FILE_APPEND_DATA
// DELETE                          ← needed for rename and delete-on-close
// FILE_READ_ATTRIBUTES            ← stat without read permission
// SYNCHRONIZE                     ← needed for synchronous I/O
// READ_CONTROL, WRITE_DAC         ← DACL operations
//
// 2. What others may do while you hold it — ShareAccess
// 0                    exclusive — no other opens
// FILE_SHARE_READ      others may read
// FILE_SHARE_WRITE     others may write
// FILE_SHARE_DELETE    others may rename or delete
// This is the inverse of what you'd expect to read: it's not your sharing mode, it's what you permit others.
//
// 3. Create or open? — CreateDisposition
// FILE_CREATE          fail if exists
// FILE_OPEN            fail if not exists
// FILE_OPEN_IF         create if not exists, open if exists
// FILE_OVERWRITE       fail if not exists, truncate if exists
// FILE_OVERWRITE_IF    create or truncate
// FILE_SUPERSEDE       replace entirely if exists
//
// 4. How to open — CreateOptions
// FILE_DIRECTORY_FILE         must be a directory
// FILE_NON_DIRECTORY_FILE     must not be a directory
// FILE_OPEN_REPARSE_POINT     stop at reparse point, do not follow
// FILE_OPEN_FOR_BACKUP_INTENT use SeBackupPrivilege bypass if available
// FILE_DELETE_ON_CLOSE        delete when last handle closes
// FILE_SYNCHRONOUS_IO_NONALERT synchronous I/O (needs SYNCHRONIZE in DesiredAccess)
// FILE_SEQUENTIAL_ONLY        hint: sequential access pattern

		handle open(npath p, ACCESS_MASK access, ULONG share, ULONG disposition, ULONG options, ULONG oa_flags = 0) const;
		handle open(ULONGLONG fileId, ACCESS_MASK access, ULONG share, ULONG disposition, ULONG options, ULONG oa_flags = 0) const;

		std::vector<file_directory_info> read_directory(npath p) const;

		void close(const handle& h) const;
		bool exists(npath p) const;
		bool dir_exists(npath p) const;
		bool is_fs(npath p) const;
		fs_info get_fs_info(const handle& dev) const;

		UINT64 disk_size(const handle& hDevice) const;
		std::vector<nstring> mounts() const;
		void dismount(const handle& hDevice) const;
		void rename(const handle& sp, npath dp, BOOLEAN replace);
		// PIDs of other processes holding a handle open on p (not a handle count -- see .cpp)
		std::vector<ULONG_PTR> processes_using(const handle& hFile) const;
		const nstring get_type(npath p) const;
		const nstring get_type(const handle& hFile) const;

		file_directory_info get_info(npath p) const;
		file_attrs get_info(const handle& hFile) const;
		void set_info(const handle& hFile, file_attrs f) const;

		LONGLONG get_size(const handle& hFile) const;
		void unlink_file(const handle& hFile, bool ignore_readonly = false) const;
		void delete_file(const handle& hFile) const;

		ULONG read_data(const handle& h, void* buf, ULONG len) const;
		void write_data(const handle& h, const void* buf, ULONG len) const;

		// Read all EAs as a raw FILE_FULL_EA_INFORMATION chain; returns empty if none.
		std::vector<BYTE> read_ea(const handle& h) const;
		void write_ea(const handle& h, const std::vector<BYTE>& ea) const;
		// Parse a raw EA buffer into name→value pairs.
		static std::unordered_map<nstring, std::vector<BYTE>> parse_ea(const std::vector<BYTE>& raw);

		void write_reparse(const handle& hDir, reparse_info r) const;
		reparse_info read_reparse(const handle& h) const;

		reparse_info reparse_symlink(nstring target, nstring display, bool relative) const;
		reparse_info reparse_junction(npath dest, npath target) const;

		ads_info list_ads(const handle& hFile) const;

		void create_file(npath p) const;
		void create_directory(npath p) const;
		void create_hardlink(const handle& hFile, npath dest);
		//void create_symlink(npath dest, npath target, bool directory, bool relative) const;
		//void create_junction(npath dest, npath target) const;

	};

}
#endif
