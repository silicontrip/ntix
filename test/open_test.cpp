#include <iostream>
#include <iomanip>
#include "nstring.hpp"
#include "npath.hpp"
#include "narguments.hpp"

using namespace std;
using namespace ntix;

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

int main(int argc, char* argv[]) {
	try {

		narguments ag(argc,argv);
		if (!ag.parse())
		{
			cerr << "usage: path_test <nt_file_path>" << endl;
			exit(1);
		}

		if (ag.argument_size()<1) {
			cerr << "usage: path_test <nt_file_path>" << endl;
			exit(1);
		}

		NtixFileLib* nfl = NtixFileLib::get_instance();

		int acc[] = {1,2,4,8,16,32,64,128,256,65536,131072,262144,524288,1048576};


		for (nstring a : ag.get_arguments())
		{
			npath pp(a);
			vector<npath> exp = pp.glob_expand();
			for (npath p : exp) {
				cout << p << " elements: " << p.size() << endl;
				npath fq = p.resolve();

				for (ULONG access: acc)
				{
					try {
						handle h = nfl->open(fq,access,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,FILE_OPEN,FILE_OPEN_FOR_BACKUP_INTENT);
						cout << "access " << setw(12) << access_str(access) << " ALLOWED ";
						nfl->close(h);

						cout << "(";
						bool first = true;
						UINT display = 7;
						for(ULONG share=0; share < 8; share++)
						{
							if ((share & display) == share)
							{
								try {
									handle h = nfl->open(fq,access,share,FILE_OPEN,FILE_OPEN_FOR_BACKUP_INTENT);
									display &= share;
									nfl->close(h);
									if (!first)
										cout << " ";
									first = false;
									cout << share_str(share);
								} catch (nexception& e) { }
							}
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
