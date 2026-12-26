#include "NtixFileLib.hpp"
#include "NtixObjectLib.hpp"
#include "NtixRegistryLib.hpp"
#include "narguments.hpp"
#include "npath.hpp"
#include "nstring.hpp"
#include "nexception.hpp"

#include <iostream>
#include <sstream>
#include <iomanip>
#include <algorithm>

using namespace std;
using namespace ntix;


nstring attribute_str(ULONG a)
{
	string as = "";

	as += a & 0x400000 ? "D" : "-";  // recall on data access
	as += a & 0x100000 ? "U" : "-"; // unpinned
	as += a & 0x80000 ? "P" : "-"; // pinned
	as += a & 0x40000 ? "O" : "-"; // contains EA also listed as recall on open
	as += a & 0x20000 ? "S" : "-"; // No scrub data
	as += a & 0x8000 ? "I" : "-"; // integrity stream
	as += a & 0x4000 ? "E" : "-"; // encrypted
	as += a & 0x2000 ? "-" : "i"; // flag to indicate NOT something (content not indexed)
	as += a & 0x1000 ? "o" : "-"; // offline
	as += a & 0x800 ? "C" : "-"; // compressed
	as += a & 0x400 ? "R" : "-"; // reparse
	as += a & 0x200 ? "s" : "-"; // sparse
	as += a & 0x100 ? "t" : "-"; // temporary
	// as += a & 0x80 ? "n" : "-"; // normal, not system, not hidden
	// as += a & 0x40 ? "b" : "-";  // device
	as += a & 0x20 ? "a" : "-"; // archive
	as += a & 0x10 ? "d" : "-"; // directory
	as += a & 0x4 ? "y" : "-"; // system
	as += a & 0x2 ? "h" : "-"; // hidden
	as += a & 0x1 ? "-" : "w"; // read only, as opposed to not writable

	return nstring(as);
}

static string g_months[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};


nstring date_formatter(LONGLONG win_time)
{
	std::time_t curr_time = NtixCoreLib::get_instance()->system_time() / 10000000  - 11644473600;
	std::time_t mtime_sec = (win_time / 10000000) - 11644473600;
	std::tm* mtime = std::localtime(&mtime_sec);

	ostringstream ss;

	if (curr_time - mtime_sec < 15724800)
		ss << setfill(' ') << setw(2) << mtime->tm_mday << " " <<  g_months[mtime->tm_mon] << " " << setfill('0') << setw(2) << mtime->tm_hour << ":"  << setw(2) << mtime->tm_min;
	else
		ss << setfill(' ') << setw(2) << mtime->tm_mday << " " <<  g_months[mtime->tm_mon] << " " << setw(5) << mtime->tm_year + 1900;

	return nstring(ss.str());
}

bool sortObjectName(const directory_info& a, const directory_info& b)
{
	return a.name.compare(b.name) < 0;
}

bool sortFileName(const file_directory_info& a, const file_directory_info& b)
{
	return a.name.compare(b.name) < 0;
}

bool sortKeyName(const key_entry& a, const key_entry& b)
{
	return a.name.compare(b.name) < 0;
}


class NtixLs {

	public:
		bool dont_follow_symlinks_;
		bool dont_follow_directories_;
		bool long_format_;
		bool recursive_;
		bool classify_;
		bool hex_;
		bool escape_;
		bool nocross_;

		bool sortsize_;
		bool sortdate_;
		bool sortreverse_;
		bool list_ads_;


		nstring format_name (nstring s)
		{
			stringstream ss;
			if (hex_)
			{
					ss << "<";
					std::wstring  w = s.wc_str();
					for (ULONG i=0; i < w.size(); i++)
						ss << hex << w[i];
					ss << ">";
					return nstring(ss.str());
			} else if (escape_) {
				for (ULONG i=0; i < s.size(); i++)
				{
					char c = s[i];
					if (c < 32 || c > 126)
						ss << "\\x" << hex << c;
					else
						ss << c;

				}
				return nstring(ss.str());
			} else {
				return s;
			}

		}

		void print_columns(vector<nstring>entries) {
			int width = NtixCoreLib::get_instance()->terminal_width();
			int max_len = 0;
			size_t count = entries.size();
			for (nstring e : entries) {
				if (e.size() > max_len) max_len = e.size();
			}
			max_len += 2; // spacing
			int cols = width / max_len;
			if (cols == 0) cols = 1;
			int rows = (count + cols - 1) / cols;

			for (int r = 0; r < rows; r++) {
				for (int c = 0; c < cols; c++) {
					int idx = c * rows + r;
					if (idx < count) {
						nstring ps = format_name(entries[idx]);
						cout << left << setw(max_len) << ps;
					}
				}
				cout << endl;
			}
		}

		reparse_info read_reparse (npath p)
		{
			NtixFileLib* nfl = NtixFileLib::get_instance();
			handle hSrc = nfl->open(p.resolve(),FILE_GENERIC_READ|SYNCHRONIZE,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN,FILE_OPEN_REPARSE_POINT|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);
			reparse_info rl = nfl->read_reparse(hSrc);
			nfl->close(hSrc);
			return rl;
		}

		nstring extended_data(npath p)
		{
		    NtixFileLib* nfl = NtixFileLib::get_instance();
			try {
				handle hSrc = nfl->open(p.resolve(),FILE_READ_ATTRIBUTES|FILE_READ_EA,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,FILE_OPEN,FILE_OPEN_REPARSE_POINT|FILE_OPEN_FOR_BACKUP_INTENT);
				vector<BYTE> ea = nfl->read_ea(hSrc);
				ads_info ads = nfl->list_ads(hSrc);
				// acl_info acl = nfl->get_acl(hSrc);
				nfl->close(hSrc);

				string extended="";
				if(ea.empty())
				    extended += " ";
				else
				    extended += "@";
				if (ads.entries().size() <= 1)
				    extended += " ";
				else
	 			    extended += ":";

				// if (!acl.entries().empty())
				    // flag |= 4;
				extended += " ";
				return nstring(extended);

			} catch (nexception e) {
				return nstring("   ");
			}

		}

		void list_vector_file(npath parent, vector<file_directory_info> dl)
		{
			if (long_format_) {
				for (file_directory_info entry: dl)
				{
				    try {
						//if (entry.name == "." || entry.name == "..") continue;
						npath e(entry.name);
						nstring date_str = date_formatter(entry.wtime);
						nstring ed = extended_data(parent.append_path(e));
						if (entry.attrib & 0x400)
						{
							try {
								reparse_info rl = read_reparse(parent.append_path(e));
								cout << attribute_str(entry.attrib) << ed << " " << setfill(' ') << setw(10) << entry.size << " " << date_str << " " << format_name(entry.name) << " -> " << rl.sub_name() << endl;
							} catch (nexception& e) {
								cout << attribute_str(entry.attrib) << ed << " " << setfill(' ') << setw(10) << entry.size << " " << date_str << " " << format_name(entry.name) << " -> [" << e.status_str() << "]" << endl;
							}

						} else {
							cout << attribute_str(entry.attrib) << ed << " " << setfill(' ') << setw(10) << entry.size << " " << date_str << " " << format_name(entry.name) << endl;
						}
						if (list_ads_) {
							try {
								NtixFileLib* nfl = NtixFileLib::get_instance();
								handle h = nfl->open(parent.append_path(e),
									FILE_READ_ATTRIBUTES|SYNCHRONIZE,
									FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
									FILE_OPEN,
									FILE_OPEN_REPARSE_POINT|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);
								ads_info ai = nfl->list_ads(h);
								nfl->close(h);
								for (ads_entry& ae : ai.entries()) {
									if (ae.name == "::$DATA") continue;
									cout << "  " << ae.name << "\t" << ae.size << endl;
								}
							} catch (const nexception&) {}
						}
					} catch (const nexception& ec) {
					    cerr << "ls: " << entry.name <<" error: " << ec << endl;
					}
				}

			} else {
				vector<nstring> ne;
				for (file_directory_info entry: dl)
					ne.push_back(entry.name);
				print_columns(ne);
			}

		}

		void list_vector_object(npath parent, vector<directory_info> dl)
		{
#ifdef DEBUG
			cerr << "DEBUG: ls: list_vector_object(" << parent << ", dl)" << endl;
#endif
			if (long_format_) {
				for (directory_info entry: dl)
					if (entry.type == "SymbolicLink")
					{
						try {
							npath child(entry.name);
							npath link = NtixObjectLib::get_instance()->get_symbolic_link_path(parent.append_path(child).resolve());
							cout << "o " << setw(20) << entry.type << " " << entry.name << " -> " << link <<  endl;
						} catch (nexception& e) {
							cout << "o " << setw(20) << entry.type << " " << entry.name << " -> [" << e.status_str() << "]" <<  endl;
						}
					} else {
						cout << "o " << setw(20) << entry.type << " " << entry.name << endl;
					}

			} else {
				vector<nstring> ne;
				for (directory_info entry: dl)
					ne.push_back(entry.name);
				print_columns(ne);
			}

		}

		void list_vector_key(npath parent, vector<key_entry> dl)
		{
			NtixRegistryLib* nrl = NtixRegistryLib::get_instance();
			if (long_format_)
			{
				for (key_entry entry: dl)
				{

					nstring date_str = date_formatter(entry.wtime);
					npath fp = parent.append_path(npath(entry.name));

					//cerr << "DEBUG: ls list_vector_key: long_format_ " << entry.name << endl;


					try {
						if (nrl->is_symlink(fp))
						{
							npath link = nrl->get_symbolic_link_path(fp);
							cout << "k " << date_str << " " << entry.name << " -> " << link << endl;
						} else {
							cout << "k " << date_str << " " << entry.name << endl;
						}
					} catch (nexception& e) {
						cout << "k " << date_str << " " << entry.name << endl;
					}
					//cerr << "DEBUG: ls list_vector_key: long_format_ EOL" << endl;

				}
			} else {
				vector<nstring> ne;
				for (key_entry entry: dl)
					ne.push_back(entry.name);
				print_columns(ne);
			}
		}

		void list_directory(npath p)
		{
			try {

				npath path = p.resolve();
				nstring t = path.type();

				// cerr << "DEBUG: path: " << path << " type: " << t << endl;

				if (t == "File") {
					vector<file_directory_info> dl = NtixFileLib::get_instance()->read_directory(path);
					std::sort(dl.begin(), dl.end(), sortFileName);
					list_vector_file(p,dl);
					if (recursive_)
						for (file_directory_info f : dl)
						{
							// need link tracking to avoid cyclic listings.
							if ((f.attrib & 0x10 && !(f.name == ".") && !(f.name == "..")) && !(dont_follow_symlinks_ && (f.attrib & 0x400)))
							{
								npath fp(f.name);
								npath np = p.append_path(fp);
								cout << endl << np << ":" << endl;
								list_directory(np);
							}
						}
				} else if (t == "Object") {
					vector<directory_info> dl = NtixObjectLib::get_instance()->read_directory(path);
					std::sort(dl.begin(), dl.end(), sortObjectName);
					list_vector_object(p,dl);
					if (recursive_)
					{
						for (directory_info f : dl)
						{
							if (f.type == "Directory")
							{
								npath fp(f.name);
								npath np = p.append_path(fp);
								cout << endl << np << ":" << endl;
								list_directory(np);
							}
							if (f.type == "Device" && !nocross_)
							{
								try {
									npath fp(f.name);
									npath np = p.append_path(fp);
									if (NtixFileLib::get_instance()->is_fs(np.with_trailing()))
									{
										//cout << "Device exists" << endl;
										cout << endl << np.with_trailing() << ":" << endl;
										list_directory(np.with_trailing());
									}
								} catch (nexception& e) {
									;
								}
							}
						}
					}
				} else if (t == "Key") {
					vector<key_entry> dl = NtixRegistryLib::get_instance()->read_keys(path);
					std::sort(dl.begin(), dl.end(), sortKeyName);
					list_vector_key(p,dl);
					if (recursive_)
					{
						for (key_entry f : dl)
						{
							// however a key might be empty
							npath fp(f.name);
							npath np = p.append_path(fp);
							cout << endl << np << ":" << endl;
							list_directory(np);
						}
					}
				}
			} catch (nexception& e) {
				switch (e.status()) {
					case STATUS_OBJECT_TYPE_MISMATCH:
						cerr << "ls: " << p << ": not a directory" << endl;
						break;
					case STATUS_OBJECT_NAME_INVALID:
						cerr << "ls: " << p << ": invalid path" << endl;
						break;
					case STATUS_OBJECT_NAME_NOT_FOUND:
						cerr << "ls: " << p << ": no such file or object" << endl;
						break;
					case STATUS_OBJECT_PATH_NOT_FOUND:
						cerr << "ls: " << p << ": path not found" << endl;
						break;
					default:
						//cerr << "ls: " << path << ": " << e.status_str() << " " << hex << "(0x" << e.status() << ")" << endl;
						cerr << "ls: " << p << ": " << e << endl;
				}
			}
		}

};



int main (int argc, char* argv[])
{

	narguments ag(argc,argv);

	ag.add_req("P","",0);
	ag.add_req("l","",0);
	ag.add_req("R","recurse",0);
	ag.add_req("d","",0);
	ag.add_req("x","",0);
	ag.add_req("S","size",0);
	ag.add_req("t","time",0);
	ag.add_req("r","reverse",0);
	ag.add_req(":","",0);

	if (!ag.parse())
	{
		cerr << "usage: ls [-:dlPRrStx] <nt_path>" << endl;
		exit(1);
	}

	NtixLs ls;

	ls.dont_follow_symlinks_ = ag.has_option("P");
	ls.long_format_ = ag.has_option("l");
	ls.recursive_ = ag.has_option("R");
	ls.dont_follow_directories_ = ag.has_option("d");
	ls.nocross_ = ag.has_option("x");
	ls.sortdate_ = ag.has_option("t");
	ls.sortsize_ = ag.has_option("S");
	ls.sortreverse_ = ag.has_option("r");
	ls.list_ads_ = ag.has_option(":");

	NtixObjectLib* nol = NtixObjectLib::get_instance();
	NtixFileLib* nfl = NtixFileLib::get_instance();
	//NtixRegistryLib* nrl = NtixRegistryLib::get_instance();

	if (ag.argument_size() == 0)
	{
		try {
			// list directory short/long
			npath cwd(".");
			ls.list_directory(cwd);
		} catch (nexception& e) {
			cerr << "ls: " << e << endl;
		}

	} else {

		// how to handle glob
		// is glob?
		// get parent
		// list parent
		// match

		vector<nstring> entries;

		for(nstring arg: ag.get_arguments())
		{
			npath apath(arg);
			for (npath relpath : apath.glob_expand())
				entries.push_back(relpath.nstr());
		}

		vector<npath> files;
		vector<npath> dirs;

		for (nstring ent : entries)
		{
			npath relpath = npath(ent);
			try {
				npath path = relpath.resolve();
				nstring pt = path.type();

				if (pt == "File") {
					nstring ft = nfl->get_type(path);

					//cerr << "ls: DEBUG: path: " << path << " type: " << ft << endl;

					if (ft == "Directory" && !ls.dont_follow_directories_)
						dirs.push_back(relpath);
					else if (ft == "Reparse-Directory" && !ls.dont_follow_symlinks_)
						dirs.push_back(relpath);
					else
						files.push_back(relpath);
				} else if (pt == "Object") {
					nstring ft = nol->get_type(path);
					if (ft == "Directory" || ft == "Key")
					{
						dirs.push_back(relpath);
					}
					else if (ft == "Device")
					{
						try {
							npath fp(ent + "\\");
							if (NtixFileLib::get_instance()->is_fs(fp.resolve()))
								dirs.push_back(relpath.append_path(fp));
						} catch (nexception& e) {
							;
						}
					}
					else
						files.push_back(relpath);
				} else if (pt == "Key") {
					dirs.push_back(relpath);
				}
			} catch (nexception& e) {
				;
			}
		}

		bool first = true;
		vector<directory_info> olist;
		vector<file_directory_info> flist;
		vector<key_entry> klist;
		for (npath relpath : files)
		{
			try {

				npath path = relpath.resolve();

				nstring pt = path.type();

				if (pt == "File") {
					file_directory_info entry = nfl->get_info(path);
					entry.name = relpath.nstr();
					flist.push_back(entry);
				} else if (pt == "Object") {
					nstring ot = nol->get_type(path);
					olist.push_back({path.nstr(),ot});
				}
				/* a key path is always a container
				else if (pt == "Key") {
					key_info ki = nrl->get_info(path);
					klist.push_back({path.nstr(),ki.wtime});
				}
				*/
			} catch (nexception& e) {
				switch (e.status()) {
					case STATUS_OBJECT_TYPE_MISMATCH:
						cerr << "ls: " << relpath << ": not a directory" << endl;
					break;
					case STATUS_OBJECT_NAME_INVALID:
						cerr << "ls: " << relpath << ": invalid path" << endl;
						break;
					case STATUS_OBJECT_NAME_NOT_FOUND:
						cerr << "ls: " << relpath << ": no such file or object" << endl;
						break;
					case STATUS_OBJECT_PATH_NOT_FOUND:
						cerr << "ls: " << relpath << ": path not found" << endl;
						break;
					default:
						//cerr << "ls: " << path << ": " << e.status_str() << " " << hex << "(0x" << e.status() << ")" << endl;
						cerr << "ls: " << relpath << ": " << e << endl;
				}
			}
			first = false;
		}

		ls.list_vector_file(npath(".").resolve(),flist);
		ls.list_vector_object(npath(""),olist);
		// ls.list_vector_key(npath(""),klist);

		for (npath relpath : dirs)
		{
			try {

				if (!first)
					cout << endl;
				first = false;
				if (dirs.size() > 1)
					cout << relpath << ":" << endl;

				ls.list_directory(relpath);

			} catch (nexception& e) {
				switch (e.status()) {
					case STATUS_OBJECT_TYPE_MISMATCH:
						cerr << "ls: " << relpath << ": not a directory" << endl;
						break;
					case STATUS_OBJECT_NAME_INVALID:
						cerr << "ls: " << relpath << ": invalid path" << endl;
						break;
					case STATUS_OBJECT_NAME_NOT_FOUND:
						cerr << "ls: " << relpath << ": no such file or object" << endl;
						break;
					case STATUS_OBJECT_PATH_NOT_FOUND:
						cerr << "ls: " << relpath << ": path not found" << endl;
						break;
					default:
						//cerr << "ls: " << path << ": " << e.status_str() << " " << hex << "(0x" << e.status() << ")" << endl;
						cerr << "ls: " << relpath << ": " << e << endl;
				}
			}
			first = false;
		}
	}
}
