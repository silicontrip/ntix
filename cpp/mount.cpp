#include "NtixFileLib.hpp"

#include "nexception.hpp"

using namespace std;
using namespace ntix;

nstring fs_opts(ULONG attr)
{
   	string as = "";
    if ((attr & 1) == 1)
        as += ", casesensitive";
    if ((attr & 2) == 2)
        as += ", casepreserve";
    if ((attr & 4) == 4)
        as += ", unicode";
    if ((attr & 8) == 8)
        as += ", acl";
    if ((attr & 16) == 16)
        as += ", compression";
    if ((attr & 32) == 32)
        as += ", quotas";
    if ((attr & 64) == 64)
        as += ", sparse";
    if ((attr & 128) == 128)
        as += ", reparse";
    if ((attr & 256) == 256)
        as += ", remote";
    if ((attr & 512) == 512)
        as += ", cleanup";
    if ((attr & 1024) == 1024)
        as += ", unlink";
    if ((attr & 0x8000) == 0x8000)
        as += ", compressed";
    if ((attr & 0x10000) == 0x10000)
        as += ", ids";
    if ((attr & 0x20000) == 0x20000)
        as += ", encryption";
    if ((attr & 0x40000) == 0x40000)
        as += ", streams";
    if ((attr & 0x80000) == 0x80000)
        as += ", readonly";
    if ((attr & 0x100000) == 0x100000)
        as += ", writeonce";
    if ((attr & 0x200000) == 0x200000)
        as += ", transactions";
    if ((attr & 0x400000) == 0x400000)
        as += ", hardlinks";
    if ((attr & 0x800000) == 0x800000)
        as += ", xattr";
    if ((attr & 0x1000000) == 0x1000000)
        as += ", open-fileid";
    if ((attr & 0x2000000) == 0x2000000)
        as += ", usn";
    if ((attr & 0x4000000) == 0x4000000)
        as += ", integrity";
    if ((attr & 0x8000000) == 0x8000000)
        as += ", blockref";
    if ((attr & 0x10000000) == 0x10000000)
        as += ", sparsevdl";
    if ((attr & 0x20000000) == 0x20000000)
        as += ", dax";
    if ((attr & 0x40000000) == 0x40000000)
        as += ", ghosting";

    return nstring(as);
}

int main (int argc, char* argv[])
{
    NtixFileLib* nfl = NtixFileLib::get_instance();
	try {
		vector<nstring> m = nfl->mounts();

		for (nstring mlink : m)
		{
		    try {
			npath plink(mlink);
			HANDLE dev = nfl->open(plink,SYNCHRONIZE|FILE_GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,FILE_OPEN,FILE_NON_DIRECTORY_FILE|FILE_SYNCHRONOUS_IO_NONALERT);
			fs_info fs = nfl->get_fs_info(dev);
			nstring fsopt = fs_opts(fs.attr());
			nfl->close(dev);
			cout << plink.normalise() << " on " << mlink << " (" << fs.name() << fsopt <<")" << endl;
			//cout << mlink << " -> " << plink.normalise() << endl;
          } catch (nexception& e) {
              cout << e << endl;
          }
		}

	} catch (nexception& e) {
		cout << e << endl;
	}
}
