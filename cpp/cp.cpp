#include "NtixFileLib.hpp"
#include "NtixObjectLib.hpp"
#include "narguments.hpp"
#include "npath.hpp"
#include "nstring.hpp"
#include "nexception.hpp"
#include <sstream>
#include <iomanip>
#include <cmath>
#include <type_traits>

using namespace std;
using namespace ntix;

// #define DEBUG

class NtixCp {

    private:

        // rsync-style progress: redrawn in place on stderr as
        //   1,234,567  45%  1,234,567.89 bytes/sec  0:00:12
        static std::string commas(LONGLONG n)
        {
            std::string s = std::to_string(n);
            std::string out;
            for (int i = (int)s.size() - 1, count = 0; i >= 0; --i, ++count)
            {
                if (count > 0 && count % 3 == 0)
                    out.push_back(',');
                out.push_back(s[i]);
            }
            return std::string(out.rbegin(), out.rend());
        }

        static std::string format_rate(double rate)
        {
            long whole = (long)rate;
            int frac = (int)((rate - whole) * 100.0 + 0.5);
            if (frac >= 100) { whole += 1; frac -= 100; }
            std::ostringstream ss;
            ss << commas(whole) << "." << std::setfill('0') << std::setw(2) << frac;
            return ss.str();
        }

        static std::string format_eta(double seconds)
        {
            if (seconds < 0 || !std::isfinite(seconds))
                return "?";
            long total = (long)seconds;
            long h = total / 3600;
            long m = (total % 3600) / 60;
            long s = total % 60;
            std::ostringstream ss;
            ss << h << ":" << std::setfill('0') << std::setw(2) << m
               << ":" << std::setw(2) << s;
            return ss.str();
        }

        static void print_progress(LONGLONG done, LONGLONG total, LONGLONG start, LONGLONG now)
        {
            double elapsed = (now - start) / 10000000.0; // 100ns ticks -> seconds
            double rate = elapsed > 0.0 ? (double)done / elapsed : 0.0;
            double pct = total > 0 ? (double)done / (double)total * 100.0 : -1.0;
            double eta = (total > 0 && rate > 0.0) ? (double)(total - done) / rate : -1.0;

            std::ostringstream ss;
            ss << std::setfill(' ') << std::setw(16) << commas(done) << "  ";
            if (pct >= 0.0)
                ss << std::setw(3) << (int)pct << "%";
            else
                ss << "--%";
            ss << "  " << format_rate(rate) << " bytes/sec  " << format_eta(eta);

            std::string line = ss.str();
            // pad to the console width so a shorter redraw overwrites the tail
            // of the previous, longer line
            int width = NtixCoreLib::get_instance()->terminal_width();
            if ((int)line.size() < width)
                line.append((size_t)(width - (int)line.size()), ' ');

            cerr << '\r' << line << flush;
        }

        void copy_data(const handle& hSrc, const handle& hDst, LONGLONG total) const
        {
            NtixCoreLib* ncl = NtixCoreLib::get_instance();
            NtixFileLib* nfl = NtixFileLib::get_instance();

            LONGLONG start = 0;
            if (progress_)
                start = ncl->system_time();

            // 4096-byte aligned buffer required for direct device I/O
            auto buf_del = [](void* p) { _aligned_free(p); };
            std::unique_ptr<void, decltype(buf_del)> raw(_aligned_malloc(blocksize_, 4096), buf_del);
            if (!raw.get())
                throw nexception("copy_data: _aligned_malloc", 0xC0000017L);

            LONGLONG done = 0;
            LONGLONG last_print = 0;

            try {
                while (true)
                {
                    ULONG bytesRead = nfl->read_data(hSrc, raw.get(), blocksize_);
                    if (bytesRead == 0)
                        break;
                    nfl->write_data(hDst, raw.get(), bytesRead);
                    done += bytesRead;

                    if (progress_)
                    {
                        LONGLONG now = ncl->system_time();
                        if (now - last_print >= 1000000) // 100ms
                        {
                            print_progress(done, total, start, now);
                            last_print = now;
                        }
                    }
                }
            } catch (...) {
                if (progress_)
                    cerr << endl;
                throw;
            }

            if (progress_)
            {
                print_progress(done, total, start, ncl->system_time());
                cerr << endl;
            }
        }

        // this is only used on files
        static void make_reparse(npath s, npath d)
        {
            // type: 0=symlink file, 1=symlink dir, 2=junction
            NtixFileLib* nfl = NtixFileLib::get_instance();
            reparse_info r = nfl->reparse_symlink(s.resolve().nstr(),s.nstr(),false);
            handle hDst = nfl->open(d.resolve(),FILE_WRITE_DATA|SYNCHRONIZE,FILE_SHARE_READ,FILE_CREATE,FILE_OPEN_FOR_BACKUP_INTENT|FILE_NON_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);
            nfl->write_reparse(hDst,r);
            nfl->close(hDst);
        }

        static void make_hardlink(npath s, npath d)
        {
            NtixFileLib* nfl = NtixFileLib::get_instance();
            handle hSrc = nfl->open(d.resolve(),FILE_WRITE_DATA|SYNCHRONIZE,FILE_SHARE_READ,FILE_OPEN,FILE_OPEN_FOR_BACKUP_INTENT|FILE_NON_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);
            nfl->create_hardlink(hSrc, d.resolve());
            nfl->close(hSrc);
        }

	public:
		bool verbose_; // v
		bool recursive_; // r R
		bool follow_reparse_; // H links on command line are followed
		bool follow_all_reparse_; // L links found during recursion are followed
		bool force_; // f
		bool interactive_; // i
		bool hardlink_; // l
		bool nooverwrite_; // n
		bool preserve_; // p attr, ACL, EA, ADS
		bool symboliclink_; // s
		bool progress_; // P
		bool unmount_; // u
		int blocksize_; // b

        static void copy_reparse(npath s, npath d)
        {
            NtixFileLib* nfl = NtixFileLib::get_instance();
            handle hSrc = nfl->open(s.resolve(),FILE_READ_DATA|SYNCHRONIZE,FILE_SHARE_READ,FILE_OPEN,FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);
            reparse_info r = nfl->read_reparse(hSrc);

            nstring type = nfl->get_type(hSrc);

            handle hDst;
            if (type == "Reparse-Directory")
                hDst = nfl->open(d.resolve(),FILE_WRITE_DATA|SYNCHRONIZE,FILE_SHARE_READ,FILE_CREATE,FILE_OPEN_FOR_BACKUP_INTENT|FILE_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);
            else
                hDst = nfl->open(d.resolve(),FILE_WRITE_DATA|SYNCHRONIZE,FILE_SHARE_READ,FILE_CREATE,FILE_OPEN_FOR_BACKUP_INTENT|FILE_NON_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);

            nfl->write_reparse(hDst, r);
            nfl->close(hDst);
        }

        static void make_dir(npath d)
        {
            NtixFileLib::get_instance()->create_directory(d.resolve());
        }

        static void copy_attr(const handle& hSrc, const handle& hDst)
        {

            #ifdef DEBUG
		    cerr << "NtixCp::copy_attr(" << s << ", " << d << ")" << endl;
			#endif

            NtixFileLib* nfl = NtixFileLib::get_instance();
            file_attrs fdi = nfl->get_info(hSrc);
            nfl->set_info(hDst, fdi);
        }

        static void copy_ea(const handle& hSrc, const handle& hDst)
        {
            NtixFileLib* nfl = NtixFileLib::get_instance();
            vector<BYTE> ea = nfl->read_ea(hSrc);
            if (!ea.empty())
                nfl->write_ea(hDst, ea);
        }

        static void copy_acl(const handle& hSrc, const handle& hDst)
        {
            // read source acl
            // remove inherited
            // read dest acl
            // smart merge A/D match, SID match, Flags match
            // write acl
        }

        static void copy_ads(const handle& hSrc, const handle& hDst)
        {
            // list ADS
            //  for (ads name)
            //    copy_data
        }

		// data copier source file to destination file
		// for directory targets filename must be appended
		void copy_entry(npath s, npath d, bool follow) const
		{

		    #ifdef DEBUG
		    cerr << "NtixCp::copy_entry(" << s << ", " << d << ", " << follow << ")" << endl;
			#endif

		    NtixFileLib* nfl = NtixFileLib::get_instance();
			NtixObjectLib* nol = NtixObjectLib::get_instance();

			handle hSrc;
			handle hDst;

 			if (hardlink_)
 			{
		        // hSrc = nfl->open(s.resolve(),SYNCHRONIZE|FILE_WRITE_DATA,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN,FILE_NON_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_OPEN_REPARSE_POINT|FILE_SYNCHRONOUS_IO_NONALERT);

				make_hardlink(s, d);
				return;
 			} else if (symboliclink_) {

 			    make_reparse(s,d);
                return;
 			}


			if (follow) {
			    if (preserve_)
			        hSrc = nfl->open(s.resolve(),SYNCHRONIZE|FILE_READ_DATA|FILE_READ_ATTRIBUTES|READ_CONTROL|FILE_READ_EA,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN,FILE_NON_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);
			    else
			        hSrc = nfl->open(s.resolve(),SYNCHRONIZE|FILE_READ_DATA,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN,FILE_NON_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);
			} else {
			    if (preserve_)
			        hSrc = nfl->open(s.resolve(),SYNCHRONIZE|FILE_READ_DATA|FILE_READ_ATTRIBUTES|READ_CONTROL|FILE_READ_EA,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN,FILE_NON_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_OPEN_REPARSE_POINT|FILE_SYNCHRONOUS_IO_NONALERT);
			    else
			        hSrc = nfl->open(s.resolve(),SYNCHRONIZE|FILE_READ_DATA,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN,FILE_NON_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_OPEN_REPARSE_POINT|FILE_SYNCHRONOUS_IO_NONALERT);
			}

            LONGLONG total = 0;


			if (s.type() == "Object")
			{
			    nstring otype = nol->get_type(s);

				// same overwrite logic required
				if (otype == "Device"){
                    if (progress_)
                            total = nfl->disk_size(hSrc);

                    if (unmount_)
                        nfl->dismount(hSrc);
				} else {
				    cerr << "cp: " << s << ": unsupported object" << endl;
					return;
				}
			}
			if (d.type() == "Object") {
			    nstring otype = nol->get_type(s);

				// same overwrite logic required
				if (otype == "Device") {
				    hDst = nfl->open(d.resolve(),SYNCHRONIZE|FILE_WRITE_DATA,FILE_SHARE_READ,FILE_OPEN,FILE_NON_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);

                    if (unmount_)
                        nfl->dismount(hDst);

				} else {
				    cerr << "cp: " << s << ": unsupported object" << endl;
					return;
				}
			} else {

    			nstring stype = nfl->get_type(s.resolve());
    			if (nfl->exists(d))
    			{
    				if (nooverwrite_)
    					return;

    			    if (interactive_)
    				{
    					stringstream ss;
    					ss << "overwrite " << d << "?";
    					if (!NtixCoreLib::get_instance()->prompt_yes(ss.str()))
    					{
    					    cerr << "not overwritten" << endl;
    						return;
    					}
    				}
                }
                try {
                    if (preserve_)
                        hDst = nfl->open(d.resolve(),SYNCHRONIZE|FILE_WRITE_DATA|FILE_WRITE_ATTRIBUTES|FILE_WRITE_EA|WRITE_DAC,FILE_SHARE_READ,FILE_OVERWRITE_IF,FILE_NON_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);
                    else
                        hDst = nfl->open(d.resolve(),SYNCHRONIZE|FILE_WRITE_DATA,FILE_SHARE_READ,FILE_OVERWRITE_IF,FILE_NON_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);
                } catch (const nexception& e) {
                    if (e.status() == 0xC0000022) {
                        if (force_)
    				    {
        					// clear read-only so the destination can be opened for writing
        					file_directory_info fdi = nfl->get_info(d.resolve());
        					if (fdi.attrib & FILE_ATTRIBUTE_READONLY)
        					{
        						fdi.attrib &= ~FILE_ATTRIBUTE_READONLY;
        						nfl->set_info(hDst, fdi);
        					}
        					// if another process holds the file open, rename it away so we
        					// can create a fresh file at the destination path
        					vector<ULONG_PTR> procs = nfl->processes_using(hDst);
        					if (!procs.empty())
        					{
        						for (;;) {
        							string post = NtixCoreLib::get_instance()->unique_string();
        							stringstream ss;
        							ss << d.nstr() << "." << post;
        							nstring tname(ss.str());
        							npath tpath(tname);
        							try {
        								nfl->rename(hDst, tpath.resolve(), false);
        								break;
        							} catch (nexception& e) {
        								if (e.status() != 0xC0000035L)
        									throw;
        							}
        						}
        					}
        				} else {
                            throw e;
                        }
                    } else {
                        throw e;
                    }
    			}
      		    if (follow || stype == "File")
                {
           	        copy_data(hSrc,hDst,total);
                    if (preserve_) {
        				copy_attr(hSrc,hDst);
        				copy_ea(hSrc,hDst);
                    }
                } else {
                    copy_reparse(s,d);
                }
            }
			nfl->close(hDst);
			nfl->close(hSrc);
        }

		void copy_item(npath s, npath d) const
		{

		    #ifdef DEBUG
		    cerr << "NtixCp::copy_item(" << d << ", " << d << ")" << endl;
			#endif

		    NtixFileLib* nfl = NtixFileLib::get_instance();

		    nstring stype = nfl->get_type(s.resolve());
			bool dexists = nfl->exists(d.resolve());
			if (dexists) {
                nstring dtype = nfl->get_type(d.resolve());
                // more logic required
                if (dtype == "File" || dtype == "Reparse")
                {
				    copy_entry(s,d,follow_all_reparse_);
					if (verbose_)
		                cout << s << " -> " << d << endl;
                } else
                    cerr << "cp: " << d << ": Is a directory" << endl;
			} else {
			    if (stype == "Directory" || (stype=="Reparse-Directory" && follow_all_reparse_))
			    {
					//make_dir(d.resolve());
					handle hDst = nfl->open(s.resolve(),FILE_GENERIC_WRITE|SYNCHRONIZE,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN_IF,FILE_OPEN_FOR_BACKUP_INTENT|FILE_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);

					if (preserve_)
					{
					    handle hSrc = nfl->open(s.resolve(),FILE_GENERIC_READ|SYNCHRONIZE,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN,FILE_OPEN_FOR_BACKUP_INTENT|FILE_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);

					    copy_attr(hSrc,hDst);
						copy_ea(hSrc,hDst);
						copy_acl(hSrc,hDst);
						nfl->close(hSrc);
					}
					nfl->close(hDst);
					if (recursive_)
					    copy_intorecursive(s,d);
				} else if (stype=="Reparse-Directory" || stype == "Reparse") {
				    copy_reparse(s,d);
					if (verbose_)
	                    cout << s << " -> " << d << endl;
				} else {
				    copy_entry(s,d,follow_all_reparse_);
					if (verbose_)
		                cout << s << " -> " << d << endl;
				}
			}
		}

		void copy_intorecursive(npath s, npath d) const
		{

		    #ifdef DEBUG
		    cerr << "NtixCp::copy_intorecursive(" << s << ", " << d << ")" << endl;
			#endif

		    NtixFileLib* nfl = NtixFileLib::get_instance();
		    vector<file_directory_info> dir = nfl->read_directory(s.resolve());
			for (file_directory_info& fd : dir)
			{
			    if (fd.name != "." && fd.name != "..")
				{
			        npath fname(fd.name);
					npath source = s.append_path(fname);
					npath dest = d.append_path(fname);
					// if (verbose_)
				    //    cout << source << " -> " << dest << endl;

			        copy_item(source,dest);
				}
			}
		}

};



void print_usage()
{
    cerr << "Usage:" << endl;
    cerr << "cp [options] <src path> [<src path] <dst path>" << endl;
    cerr << "Options:" << endl;
    cerr << " -b <number>       Use blocksize. Required for copying devices" << endl;
    cerr << " -H                Follow reparse points specified on command line" << endl;
    cerr << " -i                Prompt before overwriting destination files" << endl;
    cerr << " -L                Follow reparse points when traversing filesystem" << endl;
    cerr << " -n                Do not overwrite destination files" << endl;
    cerr << " -P                Show progress" << endl;
    cerr << " -r|-R             Recursive. Destination must be a directory" << endl;
    cerr << " -u                Unmount device before reading or writing" << endl; // Because you can't unmount as a separate discrete action, NT will mount it again
    cerr << " -v                Show each copied item" << endl;
}

int main(int argc, char *argv[]) {

    narguments ag(argc,argv);
    ag.add_req("b","blocksize",1);
    ag.add_req("h","help",0);
    ag.add_req("P","progress",0);
    ag.add_req("R","",0);
    ag.add_req("r","recursive",0);
    ag.add_req("v","verbose",0);

    ag.add_req("n","nooverwrite",0);
    ag.add_req("i","interactive",0);
    ag.add_req("H","follow",0);
    ag.add_req("u","unmount",0);

   	if (!ag.parse())
	{
		cerr << "usage: cp [-bhPRrv] <nt src path> [<nt src path>] <nt dst path>" << endl;
		exit(1);
	}

    if (ag.has_option("h"))
    {
        print_usage();
        exit(0);
    }

   	if (ag.argument_size() < 2)
    {
        cerr << "usage: cp [-bhPRrv] <nt src path> [<nt src path>] <nt dst path>" << endl;
		exit(1);
	}

    NtixCp ntixcp;

    if (ag.has_option("b"))
        ntixcp.blocksize_ = ag.get_option_for_key_as_int("b");
    else
        ntixcp.blocksize_ = 65536;
    ntixcp.recursive_ = ag.has_option("r") || ag.has_option("R");
    ntixcp.verbose_ = ag.has_option("v");
    ntixcp.progress_ = ag.has_option("P");
    ntixcp.nooverwrite_ = ag.has_option("n");
    ntixcp.interactive_ = ag.has_option("i");
    ntixcp.follow_reparse_ = ag.has_option("H");
    ntixcp.follow_all_reparse_ = ag.has_option("L");
    ntixcp.unmount_ = ag.has_option("u");

    vector<nstring> entries;

    // do not expand the final argument.
    // for(nstring arg: ag.get_arguments())
    for(int i=0; i < ag.argument_size()-1; i++)
	{
		npath apath(ag.get_argument_at(i));
		for (npath relpath : apath.glob_expand())
			entries.push_back(relpath.nstr());
	}

    npath target(ag.get_argument_at(ag.argument_size()-1));

    if (target.type() != "File")
    {
        cerr << "cp: " << target << ": not a file system path"  << endl;
		exit(1);
    }

    NtixFileLib* nfl = NtixFileLib::get_instance();
    NtixObjectLib* nol = NtixObjectLib::get_instance();

    bool target_exists = nfl->exists(target.resolve());
    bool target_is_dir = nfl->dir_exists(target.resolve());

    if (entries.size() > 1 && (!target_is_dir && target_exists))
    {
        cerr << "cp: " << target << ": Not a directory"  << endl;
		exit(1);
    }

    for (nstring ent : entries)
	{
		try {
			npath relpath = npath(ent);
			if (relpath.type() == "Object")
			{
			    // some Devices.
				nstring otype = nol->get_type(relpath); // object paths are always absolute
				if (otype=="Device")
				{
				    npath dtarget = target;

				    if (target_exists && target_is_dir)
					    dtarget = target.append_path(relpath);

					ntixcp.copy_entry(relpath,dtarget,ntixcp.follow_reparse_);
					if(ntixcp.verbose_)
					    cout << relpath << " -> " << dtarget << endl;
				}
				// Maybe add other types that NT expose like byte streams.
				// Sections?
			}
			else if (nfl->exists(relpath.resolve()))
			{
				nstring type = nfl->get_type(relpath.resolve());
				if (type=="Directory" || (type=="Reparse-Directory" && ntixcp.follow_reparse_))
				{
				    if (target_exists)
				    {
						if (ntixcp.recursive_) {
						    if (target_is_dir)
						    {
						        npath pname = relpath.basename();
                                npath dname = target.append_path(pname);
                                handle hDst = nfl->open(dname.resolve(),FILE_GENERIC_WRITE|SYNCHRONIZE,FILE_SHARE_READ|FILE_SHARE_WRITE,FILE_OPEN_IF,FILE_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);

                                //if (!nfl->exists(dname.resolve()))
                                //{
                                //    ntixcp.make_dir(dname);
								//}

                                if (nfl->dir_exists(dname.resolve()))
                                {
                         			if (ntixcp.preserve_)
    					            {
                                        handle hSrc = nfl->open(relpath.resolve(),FILE_GENERIC_READ|SYNCHRONIZE,FILE_SHARE_READ|FILE_SHARE_DELETE,FILE_OPEN,FILE_DIRECTORY_FILE|FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);

    									ntixcp.copy_attr(hSrc,hDst);
    									ntixcp.copy_ea(hSrc,hDst);
    									ntixcp.copy_acl(hSrc,hDst);
                                        nfl->close(hSrc);
    								}
                                    nfl->close(hDst);

                                    ntixcp.copy_intorecursive(relpath,dname);
                                } else
                             			cerr << "cp: " << dname << ": Not a directory"  << endl;

							}
                            else
                     			cerr << "cp: " << target << ": Not a directory"  << endl;
                        } else {
                            cerr << "cp: " << relpath << ": is a directory (not copied)" << endl;
                        }
                    } else {
   					    if (ntixcp.recursive_)
                        {
                            ntixcp.make_dir(target);
 							ntixcp.copy_intorecursive(relpath,target);
                        }
				        else
 							cerr << "cp: " << relpath << ": is a directory (not copied)" << endl;
   					}
				} else if (type=="Reparse-Directory" || type=="Reparse") {
                    if (target_exists)
                    {
                        if (target_is_dir)
                        {
                            // copies the reparse into the directory
                            npath dtarget = target.append_path(relpath);
                            ntixcp.copy_reparse(relpath,dtarget);
           					if(ntixcp.verbose_)
                                cout << relpath << " -> " << dtarget << endl;
                        }
                        else
                 			cerr << "cp: " << target << ": Not a directory"  << endl;
                    } else {
                        ntixcp.copy_reparse(relpath,target);
       					if(ntixcp.verbose_)
                            cout << relpath << " -> " << target << endl;
                    }
				}
				else
				{
				    // source file
				    npath dtarget = target;

				    if (target_exists && target_is_dir)
					    dtarget = target.append_path(relpath);

					ntixcp.copy_entry(relpath,dtarget,ntixcp.follow_reparse_);
					if(ntixcp.verbose_)
					    cout << relpath << " -> " << dtarget << endl;
				}
			} else {
				cerr << "cp: " << relpath << ": No such file or directory" << endl;
			}
		} catch (nexception& e) {
			cerr << "cp: " << e << endl;
		}
	}

}
