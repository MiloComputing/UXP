Darkside, an internet suite for Windows 95, 98 and Me and
Windows NT 3.51 and 4.0

Darkside has a web browser (Navigator), Mail & Newsgroups with an Address
Book, an HTML editor (Composer) and IRC Chat (ChatZilla). Switch between
them with the Window menu, the icons at the left of the status bar, or
Ctrl+1 (Navigator), Ctrl+2 (Mail & Newsgroups), Ctrl+3 (IRC Chat), Ctrl+4
(Composer) and Ctrl+5 (Address Book).

Built from the UXP / Pale Moon source with a compatibility layer for old
Windows versions, so it runs without KernelEx. Not affiliated with or supported by Moonchild
Productions; please don't ask for help with it on the Pale Moon forum.

Install with the setup program, or unzip the zip anywhere and run
darkside.exe. unicows.dll (Microsoft Layer for Unicode) must stay next to
darkside.exe. Needs a Pentium II or newer. The first start takes a while;
the splash screen stays up until the first window appears.

On Windows NT 4.0, install Service Pack 6a first; Internet Explorer 4 or
later isn't needed. The setup program and "Set as default browser" need an
administrator, and both apply to all users. Without an administrator, unzip
the zip into a folder of your own. On a Pentium 4 or newer, scripts run
slower than on Windows 98 or Me, because NT 4.0 doesn't support SSE2.

Windows 95 and Windows NT 3.51 support is new and has had little testing.
Both need a file that they don't come with, MSVCRT.DLL (Microsoft C Run-Time
Library); later versions of Windows have it. It is part of Microsoft's Visual
C++ 6.0 run-time files (VCREDIST.EXE, Microsoft article Q259403), and many
other programs install it too. The one on the Windows 95 CD is too old;
version 5.0 or later works. The setup program checks for it. If you use the
zip, you can also put MSVCRT.DLL next to darkside.exe.

To start in Mail & Newsgroups, run darkside.exe -mail; for Composer,
darkside.exe -edit; for IRC Chat, darkside.exe -chat. The setup program
adds Start menu shortcuts for all three.
The first time Mail & Newsgroups opens, the Account Wizard sets up a mail
or news account. Mail is kept in the Darkside profile folder.

Two themes are included: Modern (the default) and Classic, in View > Apply
Theme or Tools > Add-ons > Themes. Themes and add-ons for Pale Moon 33 to 35
from addons.palemoon.org install normally, though most themes only cover
Navigator. The built-in Strata theme is used in Safe Mode.

Website, help and downloads: https://milocomputing.github.io/darkside/
Problems: https://milocomputing.github.io/darkside/support.html#report
Source: https://github.com/MiloComputing/UXP/tree/darkside
If it crashes, C:\w9xcrash.txt has the details.
