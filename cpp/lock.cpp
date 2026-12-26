#include "NtixFileLib.hpp"
#include "nexception.hpp"
#include "narguments.hpp"

using namespace ntix;
using namespace std;

void print_usage()
{

    cout << "Usage: nt_lock [-DdRrWw] <relative | full NT path>" << endl;
    cout << "  -d, --delete    lock with delete share access" << endl;
    cout << "  -r, --read      lock with read share access" << endl;
    cout << "  -w, --write     lock with write share access" << endl;
    cout << "  -D,             open with delete access" << endl;
    cout << "  -R,             open with read access" << endl;
    cout << "  -W,             open with write access" << endl;
	cout << "example: nt_lock -d \\Device\\HarddiskVolume3\\Windows" << endl;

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
	ag.add_req("h","help",0);

	if (!ag.parse())
	{
        cerr << "Usage: nt_lock [-DdRrWw] <relative | full NT path>" << endl;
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

    if (access == SYNCHRONIZE)
    {
        cerr << argv[0] << ": WARNING no access mode (-DRW)" << endl;
    }

	vector<nstring> entries;

	for(nstring arg: ag.get_arguments())
	{
		npath apath(arg);
		for (npath relpath : apath.glob_expand())
			entries.push_back(relpath.nstr());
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
