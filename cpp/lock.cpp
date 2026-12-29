#include "NtixFileLib.hpp"
#include "nexception.hpp"
#include "narguments.hpp"

#include <iostream>
#include <iomanip>


using namespace ntix;
using namespace std;

void print_usage()
{

    cout << "Usage: nt_lock [-DdRrWw] <relative | full NT path>" << endl;
    cout << "  -d, --delete    lock with delete share access" << endl;
    cout << "  -r, --read      lock with read share access" << endl;
    cout << "  -w, --write     lock with write share access" << endl;
    cout << "  -D              open with delete access" << endl;
    cout << "  -R              open with read access" << endl;
    cout << "  -W              open with write access" << endl;
    cout << "  -t              test what ways a file can be opened" << endl;
	cout << "example: nt_lock -d \\Device\\HarddiskVolume3\\Windows" << endl;

}

string access_str(ULONG access)
{
	switch (access) {
		case 1:
			return "READ";
		case 2:
			return "WRITE";
		case 4:
			return "APPEND";
		case 8:
			return "READ_EA";
		case 16:
			return "WRITE_EA";
		case 32:
			return "EXECUTE";
		case 64:
			return "DELETE_CHILD";
		case 128:
			return "READ_ATTR";
		case 256:
			return "WRITE_ATTR";
		case 65536:
			return "DELETE";
		case 131072:
			return "READ_CONTROL";
		case 262144:
			return "WRITE_DAC";
		case 524288:
			return "WRITE_OWNER";
		case 1048576:
			return "SYNCHRONIZE";
		default:
			return "WHATCHA TALKIN BOUT WILLIS";
	}
}

string share_str(ULONG share)
{
	string ss = "";

	ss += share & FILE_SHARE_READ ? "R" : "-";  // recall on data access
	ss += share & FILE_SHARE_WRITE ? "W" : "-";  // recall on data access
	ss += share & FILE_SHARE_DELETE ? "D" : "-";  // recall on data access

	return ss;
}


int test (vector<nstring> en)
{
	NtixFileLib* nfl = NtixFileLib::get_instance();

	int acc[] = {1,2,4,8,16,32,64,128,256,65536,131072,262144,524288,1048576};

	try {
		for (nstring a : en)
		{
			npath pp(a);
			vector<npath> exp = pp.glob_expand();
			for (npath p : exp) {
				npath fq = p.resolve();

				for (ULONG access: acc)
				{
					try {
						handle h = nfl->open(fq,access,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,FILE_OPEN,FILE_OPEN_FOR_BACKUP_INTENT);
						nfl->close(h);
						cout << "access " << setw(12) << access_str(access) << " ALLOWED ";

						cout << "(";
						for(ULONG share=0; share < 8; share++)
						{
							try {
								handle h = nfl->open(fq,access,share,FILE_OPEN,FILE_OPEN_FOR_BACKUP_INTENT);
								nfl->close(h);
								cout << share_str(share);
								break;
							} catch (nexception& e) { }
						}
						cout << ")" << endl;
					} catch (nexception& e) {
						cout << "access " << setw(12) << access_str(access) << " DENIED " << e.status_str() << endl;
					}
				}
			}
		}
		return 0;
    } catch (const nexception& e) {
        cerr << "ntix error: " << e.what()
                  << " (0x" << hex << e.status() << ")\n";
        return 1;
    } catch (const exception& e) {
        cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}

int main (int argc, char* argv[])
{

	narguments ag(argc,argv);

	ag.add_req("d","delete",0);
	ag.add_req("r","read",0);
	ag.add_req("w","write",0);
	ag.add_req("D","",0);
	ag.add_req("R","",0);
	ag.add_req("W","",0);
	ag.add_req("t", "test", 0);
	ag.add_req("h","help",0);

	if (!ag.parse())
	{
        cerr << "Usage: nt_lock [-DdRrtWw] <relative | full NT path>" << endl;
        return 1;
    }

    if (ag.has_option("h")) {
        print_usage();
        return 0;
    }

	if (ag.argument_size() == 0)
	{
        cerr << "Usage: nt_lock [-DdRrWw] <relative | full NT path>" << endl;
        return 1;
    }

    ULONG access = SYNCHRONIZE;
    ULONG share = 0;

    if (ag.has_option("d"))
        share |= FILE_SHARE_DELETE;

    if (ag.has_option("r"))
        share |= FILE_SHARE_READ;

    if (ag.has_option("w"))
        share |= FILE_SHARE_WRITE;

    if (ag.has_option("D"))
        access |= DELETE;

    if (ag.has_option("R"))
        access |= FILE_GENERIC_READ;

    if (ag.has_option("W"))
    	access |= FILE_GENERIC_WRITE;

	vector<nstring> entries;

	for(nstring arg: ag.get_arguments())
	{
		npath apath(arg);
		for (npath relpath : apath.glob_expand())
			entries.push_back(relpath.nstr());
	}

	if (entries.size() == 0)
	{
		cerr << "lock: no files specified" << endl;
		return 1;
	}

    if (ag.has_option("t"))
    {
    	if (access != SYNCHRONIZE)
     	{
      		cerr << "lock: can only use test mode by itself"<<endl;
        	return 1;
      	}
     	return test(entries);
    }

    if (access == SYNCHRONIZE)
    {
        cerr <<  "lock: WARNING no access mode (-DRW)" << endl;
    }

	NtixFileLib* nfl = NtixFileLib::get_instance();

	bool success = false;
	for (nstring s: entries)
	{
		npath n(s);
		try {
			// should store these and close them...
	    	handle hFile = nfl->open(n.resolve(),access,share,FILE_OPEN,FILE_OPEN_FOR_BACKUP_INTENT|FILE_SYNCHRONOUS_IO_NONALERT);
			success = true;
		} catch (const nexception& e) {
			cerr << "lock: " << n << ": " << e.status_str() << " (0x" << hex << e.status() << ")" << endl;
		}
    }
    if (success)
    {
    	printf("Handle locked. Press enter to unlock and exit.\n");
     	getchar();
    }
    // ntix_close(hFile);

    return 0;
}
