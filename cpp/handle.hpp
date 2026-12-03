#ifndef _NTIX_HANDLE_
#define _NTIX_HANDLE_

namespace ntix {

    class handle {

typedef NTSTATUS (NTAPI *_NtClose_t)(HANDLE);

        HANDLE h_ = nullptr;
        _NtClose_t close_ = nullptr;

        bool valid() const noexcept {
            return h_ != nullptr && h_ != INVALID_HANDLE_VALUE;
        }

        void destroy() noexcept {
            if (valid() && close_) close_(h_);
            h_ = nullptr;
            close_ = nullptr;
        }

    public:
        handle() noexcept = default;
        explicit handle(HANDLE h, _NtClose_t fn) noexcept : h_(h), close_(fn) {}
        ~handle() { destroy(); }

        handle(handle&& o) noexcept : h_(o.h_), close_(o.close_) {
            o.h_ = nullptr;
            o.close_ = nullptr;
        }
        handle(const handle&) = delete;
        handle& operator=(const handle&) = delete;
        handle& operator=(handle&& o) noexcept {
            if (this != &o) {
                destroy();
                h_ = o.h_;
                close_ = o.close_;
                o.h_ = nullptr;
                o.close_ = nullptr;
            }
            return *this;
        }

        HANDLE get() const noexcept { return h_; }
        HANDLE* ptr() noexcept { return &h_; }
        HANDLE release() noexcept { HANDLE t = h_; h_ = nullptr; close_ = nullptr; return t; }
        explicit operator bool() const noexcept { return valid(); }
    };

}

#endif
