#include "npath.hpp"
#include "NtixObjectLib.hpp"
#include "NtixRegistryLib.hpp"

namespace ntix {

	// oa_/uc_/elements_ intentionally omitted from the init list -- default member
	// initializers give fresh, uncomputed caches rather than the source's stale/self pointers.
	npath::npath(const npath& other) : path_(other.path_) {}
	npath::npath(npath&& other) noexcept : path_(std::move(other.path_)) {}
	npath& npath::operator= (const npath& other)
	{
		path_ = other.path_;
		oa_ = OBJECT_ATTRIBUTES{};
		uc_ = UNICODE_STRING{};
		elements_.clear();
		return *this;
	}

	npath& npath::operator= (npath&& other) noexcept
	{
		path_ = std::move(other.path_);
		oa_ = OBJECT_ATTRIBUTES{};
		uc_ = UNICODE_STRING{};
		elements_.clear();
		return *this;
	}

	const npath npath::normalise() const
	{
		if (!absolute())
			return *this;

		//std::cerr << "ntix::npath::normalise path " << *this << std::endl;

		size_t n = size();
		for (size_t i = 1; i <= n; i++) {
			try {

				//std::cerr << "ntix::npath::normalise subpath(0," << i << ") " << subpath(0,i) << std::endl;

				npath resolved = NtixObjectLib::get_instance()->get_symbolic_link_path(subpath(0, i).strip_trailing());
				//std::cout << "ntix::npath::normalise resolved: " << resolved.str() << std::endl;

				npath remainder = subpath(i);
				//for (size_t j=0; j < size(); j++)
				//	std::cout << "ntix::npath::normalise subpath(" << j << "): " << subpath(j) << std::endl;

				npath joined = remainder.length() == 0 ? resolved : resolved.append_path(remainder);
				return trailing() ? joined.with_trailing().normalise() : joined.normalise();
			} catch (const nexception& e) {
				//std::cout << "ntix::npath::normalise nexception: " << e << std::endl;
				if (e.status() != STATUS_OBJECT_TYPE_MISMATCH)
					throw e;
				continue;  // this prefix isn't a symlink -- try one element deeper
			}
		}

		return *this;  // nothing in the path resolved as a symlink -- already normalised
	}

	std::vector<npath> npath::glob_expand() const
	{
		// If pattern has no wildcards, return as-is
		if (!nstr().is_glob())
		{
			return { *this };
		}

		//std::cerr << "npath::glob_expand(): " << *this << std::endl;


		// Resolve to absolute and split into directory + pattern
		npath abs_pattern = resolve();
		//std::cerr << "npath::glob_expand() abs_pattern: " << abs_pattern << std::endl;
		npath dir = abs_pattern.parent();
		//std::cerr << "npath::glob_expand() dir: " << dir << std::endl;

		nstring glob_part = abs_pattern.basename().nstr();
		//std::cerr << "npath::glob_expand() glob_part: " << glob_part << std::endl;


		// List and filter
		std::vector<nstring> names;

		//nstring type = dir.type();

		//std::cerr << "npath::glob_expand() parent type: " << dir.type() << std::endl;


		nstring t = dir.type();
		if (t == "File")
		{
			std::vector<file_directory_info> entries = NtixFileLib::get_instance()->read_directory(dir);
			for (const file_directory_info& e : entries) {
				// never glob-match . or .. (zsh / bash globskipdots semantics); the OM doesn't list them
				if (e.name == "." || e.name == "..")
					continue;
				names.push_back(e.name);
			}
		} else if (t == "Object") {
			std::vector<directory_info> entries = NtixObjectLib::get_instance()->read_directory(dir);
			for (const directory_info& e : entries) {
				//std::cerr << "npath::glob_expand DEBUG: entry: " << e.name << std::endl;

				names.push_back(e.name);
			}
		} else if (t == "Key") {
			std::vector<key_entry> entries = NtixRegistryLib::get_instance()->read_keys(dir);
			for (const key_entry& e : entries) {
				names.push_back(e.name);
			}
		}
		//std::cerr << "npath::glob_expand() glob_filter" <<  std::endl;

		std::vector<nstring> matches = glob_part.glob_filter(names);

		//std::cerr << "npath::glob_expand() glob_filter done" <<  std::endl;


		if (matches.empty()) {
			return {};  // No matches
		}

		// Reconstruct as absolute paths
		std::vector<npath> results;
		for (const auto& m : matches) {
			results.push_back(dir + npath(m));
		}

		// Convert back to relative if input was relative
		if (!absolute()) {
			npath pattern_dir = parent();  // e.g., "." or "subdir"

			// npath cwd = npath(".\\").resolve();  // honestly I don't think this is the fix

			//std::cerr << "npath::glob_expand() pattern_dir: " << pattern_dir << " dir: " << dir <<  std::endl;


			for (npath& r : results) {
				r = r.unresolve(pattern_dir, dir);
			}
		}

		return results;
	}

	// split on '\' or '/', dropping empty elements
	static std::vector<std::string> split_dos(const std::string& s)
	{
		std::vector<std::string> out;
		std::string cur;
		for (char c : s) {
			if (c == '\\' || c == '/') {
				if (!cur.empty()) out.push_back(cur);
				cur.clear();
			} else
				cur += c;
		}
		if (!cur.empty()) out.push_back(cur);
		return out;
	}

	static void apply_elements(std::vector<std::string>& stack, const std::vector<std::string>& elems)
	{
		for (const std::string& e : elems) {
			if (e == ".")
				continue;
			if (e == "..") {
				if (!stack.empty()) stack.pop_back();  // '..' at the OM root stays at the root
				continue;
			}
			stack.push_back(e);
		}
	}

	static npath join_om(const std::vector<std::string>& stack)
	{
		std::string r;
		for (const std::string& e : stack) r += "\\" + e;
		return npath(nstring(r.empty() ? std::string("\\") : r));
	}

	const npath npath::remove_dots() const
	{
		if (!absolute())
			return *this;
		std::vector<std::string> stack;
		apply_elements(stack, split_dos(path_.str()));
		npath r = join_om(stack);
		return trailing() ? r.with_trailing() : r;
	}

	// DOS-style / relative user path -> absolute OM path, without RtlGetFullPathName_U.
	//
	// The drive (X:) or UNC prefix is symlink-resolved FIRST and the '.'/'..' elements are then
	// applied to the resolved OM path, so C:\.. climbs out of the volume to \Device rather than
	// clamping at the drive root as Win32 would. No name is ever altered, so CON, NUL, "foo." and
	// "foo " pass through untouched.
	const npath npath::resolve() const
	{
		if (path_.front() == '\\')
			return *this;  // already OM-absolute -- ntix_resolve_path never normalizes this branch either

		const std::string in = path_.str();
		const bool dotend = [&] {
			std::vector<std::string> e = split_dos(in);
			return !e.empty() && (e.back() == "." || e.back() == "..");
		}();
		const bool want_trailing = !in.empty() && (in.back() == '\\' || in.back() == '/');

		auto is_sep = [](char c) { return c == '\\' || c == '/'; };
		auto has_drive = [](const std::string& s) {
			return s.size() >= 2 && s[1] == ':' && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z'));
		};

		std::string cwd = nstring(NtixCoreLib::get_instance()->current_directory()).str();

		// Reduce to a fully qualified DOS string: "X:\..." or "\\server\share\..."
		std::string full;
		if (has_drive(in)) {
			if (in.size() > 2 && is_sep(in[2]))
				full = in;
			else if (has_drive(cwd) && (toupper((unsigned char)cwd[0]) == toupper((unsigned char)in[0])))
				full = cwd + "\\" + in.substr(2);   // X:foo, same drive as cwd
			else
				full = in.substr(0, 2) + "\\" + in.substr(2);  // X:foo, other drive: its root (no =X: env lookup)
		} else
			full = cwd + "\\" + in;

		// Split into OM prefix + elements
		std::string prefix;
		std::vector<std::string> elems;
		if (has_drive(full)) {
			prefix = "\\??\\" + full.substr(0, 2);
			elems = split_dos(full.substr(2));
		} else if (full.size() > 1 && is_sep(full[0]) && is_sep(full[1])) {
			// \\?\X:\..., \\.\X:\..., \\server\share\...
			std::string rest = full.substr(2);
			if (rest.size() >= 2 && (rest[0] == '?' || rest[0] == '.') && is_sep(rest[1])) {
				std::string tail = rest.substr(2);
				if (has_drive(tail)) {
					prefix = "\\??\\" + tail.substr(0, 2);
					elems = split_dos(tail.substr(2));
				} else {
					prefix = "\\??";
					elems = split_dos(tail);
				}
			} else {
				prefix = "\\??\\UNC";
				elems = split_dos(rest);
			}
		} else
			throw nexception("npath::resolve unsupported path form", STATUS_OBJECT_PATH_SYNTAX_BAD);

		// symlink-resolve just the prefix (dot-free, so safe to hand to the OM)
		npath base = npath(nstring(prefix)).normalise();
		std::vector<std::string> stack = split_dos(base.str());
		apply_elements(stack, elems);

		npath result = join_om(stack);
		if (want_trailing || (dotend && stack.size() >= 2))  // "foo\.." names a directory; \Device\Vol needs the trailing \ to mean the volume root
			result = result.with_trailing();
		return result;
	}

	const npath npath::append_path(const npath& path) const
	{
		if (empty())
			return path;
		if (path_.back() == '\\' && path.nstr().front() == '\\')
			return npath(path_ + path.nstr().substr(1));
		else if ( path_.back() != '\\' && path.nstr().front() != '\\')
			return npath(path_ + '\\' + path.nstr());
		else
			return npath(path_ + path.nstr());
	}

	// user path:  .\Directory
	// converted path: \Device\HarddiskVolume3\Users\example\Directory
	// this path: \Device\HarddiskVolume3\Users\example\Directory\subdir\file.txt

	// -> .\Directory\subdir\file.txt (unless there is a bug)

	const npath npath::unresolve(const npath& user, const npath& converted) const
	{
		// we should possible do checking that the head of this path matches converted

		//std::cerr << "npath::unresolve " << *this << " user: " << user << " converted: " << converted << std::endl;

		//if (user.empty())
		//	return npath(path_.substr(converted.nstr().size()));
		//else
		return user.append_path(npath(path_.substr(converted.nstr().size())));
	}

	const std::string& npath::str() const { return path_.str(); }

	const nstring& npath::nstr() const { return path_; }

	OBJECT_ATTRIBUTES& npath::oa(ULONG oa_flags) const
	{
		if (uc_.Buffer == nullptr)
		{
			uc_ = path_.unicode_str();
			oa_.Length = sizeof(OBJECT_ATTRIBUTES);
			oa_.ObjectName = &uc_;
			oa_.RootDirectory = NULL;
			oa_.Attributes = oa_flags;
			oa_.SecurityDescriptor = NULL;
			oa_.SecurityQualityOfService = NULL;
		}
		return oa_;
	}

	size_t npath::wsize() const
	{
		return nstr().wsize();
	}

	const wchar_t* npath::wdata() const
	{
		return nstr().wdata();
	}

	bool npath::glob_match(const npath& match) const { return path_.glob_match(match.nstr()); }

	const std::vector<nstring>& npath::elements() const
	{
		if (elements_.size() > 0)
			return elements_;

		std::stringstream pathstream(path_.str());
		std::string segment;
		while(std::getline(pathstream, segment, '\\'))
		{
			if (!segment.empty())
				elements_.push_back(nstring(segment));
		}
		// getline drops the empty token after a trailing '\' -- see trailing()
		return elements_;
	}

	const nstring& npath::at(size_t index) const { return elements().at(index); }

	const nstring& npath::operator[] (size_t index) const { return elements()[index]; }

	size_t npath::length() const { return path_.size(); }

	size_t npath::size() const { return elements().size() + (absolute() ? 1 : 0); }

	bool npath::empty() const { return size() == 0; }


	const npath npath::basename() const {
		//std::cerr << "npath::basename size(): " << size() << std::endl;
		return npath(subpath(size()-1));
	}

	// \  = 0
	// \Device = 1
	// \Device\HarddiskVolume1 = 2
	// \Device\HarddiskVolume1\ = 2
	// size counts \ number except trailing

	// oh but wait, file system parents should end in a \ character
	// that includes paths like \Device\HarddiskVolume1\path the parent must be \Device\HarddiskVolume1\ and not \Device\HarddiskVolume1
	// Seriously NT what is wrong with you?

	// \Device\HarddiskVolume1\directory\file -> \Device\HarddiskVolume1\directory\ returned
	// \Device\HarddiskVolume1\path -> \Device\HarddiskVolume1\ returned
	// \Device\HarddiskVolume1\ -> \Device returned
	// \Device\HarddiskVolume1 -> \Device returned

	const npath npath::parent() const {
		nstring t = strip_trailing().type();
		if (t == "Object" || t == "Key")
			return subpath(0,size()-1);
		//if (t == "File")
		return subpath(0,size()-1).with_trailing();
	}

	const npath npath::object_parent() const
	{
		return subpath(0,size()-1);
	}

	const npath npath::file_parent() const
	{
		return subpath(0,size()-1).with_trailing();
	}

	// \Device\HarddiskVolume3\Users
	// 0\1\2\3 size = 3
	// (0,0) ->
	// (0,1) -> \ path
	// (1,1) -> Device
	const npath npath::subpath(size_t begin, size_t len) const
	{
		if (len == 0)
			return npath("");

		if (begin==0 && absolute() && len == 1)
			return npath("\\");

		std::string result;

		if (begin == 0 && absolute())
		{
			result = "\\";
			len --;
		}
		if (absolute() && begin > 0)
			begin --;

		size_t sz = elements().size();
		if (len > sz)
			len = sz;
		size_t end = begin + len;
		if (end > sz)
			end = sz;

		//std::cerr << "npath::subpath begin: " << begin << " end: " << end << std::endl;

		for (size_t i = begin; i < end; i++) {
			if (i != begin) result += '\\';
			result += elements_[i].str();
		}

		//std::cerr << "npath::subpath size(): " << size() << " end: " << end << std::endl;
		if (sz == end && trailing())
			result += "\\";


		return npath(nstring(result));
	}

	//bool npath::absolute() const { return elements()[0].empty(); }
	bool npath::absolute() const { return path_.size() > 0 && path_.front() == '\\'; }  // saves initialising elements_

	// "\" is the OM root, not a trailing separator
	bool npath::trailing() const { return path_.size() > 1 && path_.back() == '\\'; }

	const npath npath::with_trailing() const
	{
		if (path_.size() == 0 || path_.back() == '\\')
			return *this;
		return npath(path_ + '\\');
	}

	const npath npath::strip_trailing() const
	{
		if (!trailing())
			return *this;
		return npath(path_.substr(0, path_.size() - 1));
	}

	/*
	const nstring npath::type() const
	{
		if (!absolute())
			return "File";
		NtixObjectLib* nol = NtixObjectLib::get_instance();
		try {
			nstring type = nol->get_type(strip_trailing());
			//std::cerr << "DEBUG: npath::type: get_type succeeded: " << *this << std::endl;

			// \Device\ is a sloppy directory; \Device\HarddiskVolume3\ is the namespace under the device
			if (!trailing() || type == "Directory")
				return "Object";
		} catch (nexception& e) {
			// std::cerr << "DEBUG: npath::type: get_type failed " << *this << ": "  << e << std::endl;
		}
		NtixFileLib* nfl = NtixFileLib::get_instance();
		if (nfl->exists(*this))
			return "File";
		throw nexception("npath::type", STATUS_OBJECT_NAME_NOT_FOUND); // what NtCreateFile returns if not found
	}
*/
	const nstring npath::type() const
	{
		//std::cerr << "npath::type() DEBUG: path: " << *this << std::endl;

		if (!absolute())
			return "File";
		NtixObjectLib* nol = NtixObjectLib::get_instance();
		NtixFileLib* nfl = NtixFileLib::get_instance();
		// NtixRegistryLib* nrl = NtixRegistryLib::get_instance();

		size_t sz = size();
		bool file = false;
		bool key = false;
		for (int el=1; el <= sz; el++)
		{
			try {
				//std::cerr << "npath::type() DEBUG: " << el << "/" << sz << " test path: " << subpath(0,el) << std::endl;
				nstring type = nol->get_type(subpath(0,el));
				// std::cerr << "npath::type() DEBUG: type " << type << std::endl;
				if (type == "Device" && el < sz)
				{
					if(nfl->exists(subpath(0,el).with_trailing()))
					{
						//std::cerr << "npath::type() DEBUG: file system device found" << std::endl;

						file = true;
					}
				}
				if (type == "Key")
					key = true;

			} catch (nexception& e) {
				// depending on the error here we do different things... maybe?
				if (file)
					return "File";

				if (key)
					return "Key";

				if (e.status() == STATUS_OBJECT_NAME_NOT_FOUND)
					return "Object";

				//std::cerr << "npath::type() DEBUG: exception: " << e << " test path: " << subpath(0,el) <<  std::endl;

				if(nfl->exists(subpath(0,el)))
					return "File";
				else
					return "Object";
			}
		}
		if (key)
			return "Key";
		return "Object";
	}


	// TODO: CASE SENSITIVITY
	bool npath::operator==(const npath& n) const { return this->str() == n.str(); }
	bool npath::operator==(const nstring& n) const { return this->str() == n.str(); }
	bool npath::operator==(const char* n) const { return this->str() == n; }

}

ntix::npath operator+ (const ntix::npath& lhs, const ntix::npath& rhs) { return lhs.append_path(rhs); }

std::ostream& operator<<(std::ostream& os, const ntix::npath& p)
{
	os << p.str();
	return os;
}

