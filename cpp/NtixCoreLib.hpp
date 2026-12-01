#ifndef NTIX_CORE_HPP
#define NTIX_CORE_HPP

#include <string>

#include "NtixLoader.hpp"
#include "nexception.hpp"
#include "nstring.hpp"

#define NTDLL_CORE_EXPORTS \
	X(NtClose, NTSTATUS, (HANDLE)) \
	X(NtQuerySystemTime, NTSTATUS, (PLARGE_INTEGER)) \
	X(NtShutdownSystem, NTSTATUS, (ULONG)) \
	X(RtlAdjustPrivilege,NTSTATUS,(ULONG, BOOLEAN, BOOLEAN, PBOOLEAN)) \
	X(RtlMultiByteToUnicodeN, NTSTATUS, (WCHAR*, ULONG, PULONG, const char*, ULONG)) \
	X(RtlUnicodeToMultiByteN, NTSTATUS, (char*, ULONG, PULONG, const WCHAR*, ULONG)) \
	X(RtlGetFullPathName_U, NTSTATUS, (PCWSTR, ULONG, PWSTR, PWSTR*))


#define X(name, ret, args) typedef ret (NTAPI *_##name##_t) args;
NTDLL_CORE_EXPORTS
#undef X


// typedef NTSTATUS (NTAPI *_RTLMULTIBYTETOUNICODEN)(
// 	PWCH UnicodeString, ULONG MaxBytesInUnicodeString,
// 	PULONG BytesInUnicodeString, const char* MultiByteString,
// 	ULONG BytesInMultibyteString
// );
//
// typedef NTSTATUS (NTAPI *_RTLUNICODETOMULTIBYTEN)(
// 	PCHAR MultiByteString, ULONG MaxBytesInMultiByteString,
// 	PULONG BytesInMultiByteString, PCWCH  UnicodeString,
// 	ULONG BytesInUnicodeString
// );

namespace ntix {

    class handle {
        HANDLE h_ = nullptr;
        _NtClose_t close_ = nullptr;
    public:
        handle() noexcept : h_(nullptr), close_(nullptr) {}
        explicit handle(HANDLE h, _NtClose_t fn) : h_(h), close_(fn) {}
        ~handle() { if (h_) close_(h_); }
        handle(handle&& o) noexcept : h_(o.release()), close_(o.close_) {}
        handle(const handle&) = delete;
        //handle& operator=(const handle&) = delete;
        handle& operator=(handle&& o) noexcept {
            if (this != &o) {
                if (h_) close_(h_);
                h_ = o.release();
                close_ = o.close_;
            }
            return *this;
        }
        HANDLE get() const { return h_; }
        HANDLE* ptr() { return &h_; }
        HANDLE release() { HANDLE t = h_; h_ = nullptr; return t; }
        explicit operator bool() const { return h_ != nullptr; }
    };

	class NtixCoreLib {
	private:

#define X(name, ret, args) _##name##_t _##name = nullptr;
NTDLL_CORE_EXPORTS
#undef X

		NtixCoreLib();  // no one else can create one
		~NtixCoreLib(); // prevent accidental deletion

		static NtixCoreLib* ptr;

		ULONG unique_counter_ = 0;

		NTSTATUS full_pathname(PCWSTR filename, ULONG len, PWSTR buffer, PWSTR* filepart) const;
		NTSTATUS multibyte_to_unicode(WCHAR* ustr, ULONG max, PULONG bytes, const char* utf8, ULONG len) const;
		NTSTATUS unicode_to_multibyte(char* utf8, ULONG max, PULONG bytes, const WCHAR* ustr, ULONG len) const;
		NTSTATUS query_system_time(PLARGE_INTEGER sysTime) const;

	public:
		static const std::string status_str(NTSTATUS status);
		static NtixCoreLib* get_instance();

		NtixCoreLib(const NtixCoreLib&) = delete;
		NtixCoreLib(NtixCoreLib&&) = delete;
		NtixCoreLib& operator=(const NtixCoreLib&) = delete;
		NtixCoreLib& operator=(NtixCoreLib&&) = delete;

		bool adjust_privilege(ULONG privilege, bool enable, bool disable_all) const;
		std::wstring utf8_to_wide(const std::string& utf8) const;
		std::string wide_to_utf8(const std::wstring& wide) const;
		std::wstring resolve_path(const std::wstring& in) const;
		int terminal_width() const;
		ULONG_PTR process_id() const;
		bool prompt_yes(const std::string& message) const;
		void shutdown_system(ULONG mode) const;
		LONGLONG system_time() const;
		std::string unique_string();

	};
}
#endif
