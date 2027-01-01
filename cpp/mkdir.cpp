#include "NtixFileLib.hpp"
#include "nexception.hpp"
#include "narguments.hpp"

#include <iostream>
#include <iomanip>


using namespace ntix;
using namespace std;

void print_usage()
{
	cout << "Usage: mkdir [-pv] <relative | full NT path>" << endl;
}


int main (int argc, char* argv[])
{

	narguments ag(argc,argv);

	ag.add_req("p","parent",0);
	ag.add_req("v","verbose",0);
	ag.add_req("w","write",0);

	ag.add_req("h","help",0);

	if (!ag.parse())
	{
		cerr << "Usage: mkdir [-pvh] <relative | full NT path>" << endl;
		return 1;
	}

	if (ag.has_option("h")) {
		print_usage();
		return 0;
	}

	if (ag.argument_size() == 0)
	{
		cerr << "Usage: mkdir [-pv] <relative | full NT path>" << endl;
		return 1;
	}

	bool verbose = ag.has_option("v");
	bool parent = ag.has_option("p");

	vector<nstring> entries;

	for(nstring arg: ag.get_arguments())
	{
		npath apath(arg);
		for (npath relpath : apath.glob_expand())
			entries.push_back(relpath.nstr());
	}

	if (entries.size() == 0)
	{
		cerr << "mkdir: no directories specified" << endl;
		return 1;
	}

	NtixFileLib* nfl = NtixFileLib::get_instance();

	for (nstring s: entries)
	{
		npath n(s);
		try {
			if (parent)
			{
				cerr << "parent" << endl;
				vector<npath> elements;
				npath p = n;
				while (!nfl->exists(p.parent().resolve()))
				{
					p = p.parent();
					cerr << "parent: " << p << " not exist" << endl;

					elements.push_back(p);
				}
				for (int el =elements.size(); el > 0; el--)
				{
					npath pp = elements[el-1];
					cerr << "make parent: " << pp  << endl;

					handle hFile = nfl->open(pp.resolve(),SYNCHRONIZE,0,FILE_CREATE,FILE_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);
					if(verbose)
						cout << pp << endl;
					nfl->close(hFile);
				}
			}

			handle hFile = nfl->open(n.resolve(),SYNCHRONIZE,0,FILE_CREATE,FILE_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);
			if(verbose)
				cout << n << endl;
			nfl->close(hFile);
		} catch (const nexception& e) {
			cerr << "mkdir: " << n << ": " << e.status_str() << " (0x" << hex << e.status() << ")" << endl;
		}
	}

	return 0;
}
