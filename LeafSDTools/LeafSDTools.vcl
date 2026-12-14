<html>
<body>
<pre>
<h1>Build Log</h1>
<h3>
--------------------Configuration: LeafSDTools - Win32 (WCE SH4) Release--------------------
</h3>
<h3>Command Lines</h3>
Creating command line "rc.exe /l 0x409 /fo"SH4Rel/LeafSDTools.res" /d UNDER_CE=500 /d _WIN32_WCE=500 /d "NDEBUG" /d "UNICODE" /d "_UNICODE" /d "WCE_PLATFORM_STANDARDSDK_500" /d "SHx" /d "SH4" /d "_SH4_" /r "E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\LeafSDTools.rc"" 
Creating temporary file "E:\DOCUME~1\LYLYKA~1\LOCALS~1\Temp\RSPD1.tmp" with contents
[
/nologo /W3 /D _WIN32_WCE=500 /D "WCE_PLATFORM_STANDARDSDK_500" /D "SHx" /D "SH4" /D "_SH4_" /D UNDER_CE=500 /D "UNICODE" /D "_UNICODE" /D "NDEBUG" /FR"SH4Rel/" /Fp"SH4Rel/LeafSDTools.pch" /Yu"stdafx.h" /Fo"SH4Rel/" /Qsh4 /O2 /MC /c 
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\AudioCpuUpdate.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\ExitUpdateMode.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\ProdInf.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\ReadNAND.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\SDPinControl.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\UserSRAM.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\WriteNAND.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Flash.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\LeafSDTools.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Logger.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Touch.cpp"
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Utils.cpp"
]
Creating command line "clsh.exe @E:\DOCUME~1\LYLYKA~1\LOCALS~1\Temp\RSPD1.tmp" 
Creating temporary file "E:\DOCUME~1\LYLYKA~1\LOCALS~1\Temp\RSPD2.tmp" with contents
[
/nologo /W3 /D _WIN32_WCE=500 /D "WCE_PLATFORM_STANDARDSDK_500" /D "SHx" /D "SH4" /D "_SH4_" /D UNDER_CE=500 /D "UNICODE" /D "_UNICODE" /D "NDEBUG" /FR"SH4Rel/" /Fp"SH4Rel/LeafSDTools.pch" /Yc"stdafx.h" /Fo"SH4Rel/" /Qsh4 /O2 /MC /c 
"E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\StdAfx.cpp"
]
Creating command line "clsh.exe @E:\DOCUME~1\LYLYKA~1\LOCALS~1\Temp\RSPD2.tmp" 
Creating temporary file "E:\DOCUME~1\LYLYKA~1\LOCALS~1\Temp\RSPD3.tmp" with contents
[
commctrl.lib coredll.lib ceddk.lib /nologo /base:"0x00010000" /stack:0x10000,0x1000 /entry:"WinMainCRTStartup" /incremental:no /pdb:"SH4Rel/LeafSDTools.pdb" /nodefaultlib:"libc.lib /nodefaultlib:libcd.lib /nodefaultlib:libcmt.lib /nodefaultlib:libcmtd.lib /nodefaultlib:msvcrt.lib /nodefaultlib:msvcrtd.lib" /out:"SH4Rel/LeafSDTools.exe" /subsystem:windowsce,5.00 /MACHINE:SH4 
".\SH4Rel\AudioCpuUpdate.obj"
".\SH4Rel\ExitUpdateMode.obj"
".\SH4Rel\ProdInf.obj"
".\SH4Rel\ReadNAND.obj"
".\SH4Rel\SDPinControl.obj"
".\SH4Rel\UserSRAM.obj"
".\SH4Rel\WriteNAND.obj"
".\SH4Rel\Display.obj"
".\SH4Rel\Flash.obj"
".\SH4Rel\LeafSDTools.obj"
".\SH4Rel\Logger.obj"
".\SH4Rel\StdAfx.obj"
".\SH4Rel\Touch.obj"
".\SH4Rel\Utils.obj"
".\SH4Rel\LeafSDTools.res"
]
Creating command line "link.exe @E:\DOCUME~1\LYLYKA~1\LOCALS~1\Temp\RSPD3.tmp"
<h3>Output Window</h3>
Compiling resources...
Compiling...
StdAfx.cpp
Compiling...
AudioCpuUpdate.cpp
ExitUpdateMode.cpp
ProdInf.cpp
ReadNAND.cpp
SDPinControl.cpp
UserSRAM.cpp
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\UserSRAM.cpp(152) : warning C4018: '>=' : signed/unsigned mismatch
WriteNAND.cpp
Display.cpp
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(41) : warning C4244: 'argument' : conversion from 'const double' to 'unsigned long', possible loss of data
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(391) : warning C4244: '=' : conversion from 'unsigned long' to 'unsigned short', possible loss of data
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(402) : warning C4018: '<' : signed/unsigned mismatch
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(404) : warning C4018: '<' : signed/unsigned mismatch
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(424) : warning C4800: 'int' : forcing value to bool 'true' or 'false' (performance warning)
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(429) : warning C4018: '<' : signed/unsigned mismatch
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(429) : warning C4018: '<' : signed/unsigned mismatch
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(433) : warning C4244: '=' : conversion from 'unsigned long' to 'unsigned short', possible loss of data
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(565) : warning C4244: 'argument' : conversion from 'unsigned long' to 'unsigned short', possible loss of data
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Display.cpp(723) : warning C4244: '=' : conversion from 'unsigned long' to 'unsigned short', possible loss of data
Flash.cpp
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Flash.cpp(359) : warning C4129: 'S' : unrecognized character escape sequence
LeafSDTools.cpp
Logger.cpp
Touch.cpp
E:\Program Files\Microsoft eMbedded C++ 4.0\Common\EVC\MyProjects\LeafSDTools\Touch.cpp(120) : warning C4800: 'int' : forcing value to bool 'true' or 'false' (performance warning)
Utils.cpp
Generating Code...
Linking...
Creating temporary file "E:\DOCUME~1\LYLYKA~1\LOCALS~1\Temp\RSPD6.tmp" with contents
[
/nologo /o"SH4Rel/LeafSDTools.bsc" 
".\SH4Rel\StdAfx.sbr"
".\SH4Rel\AudioCpuUpdate.sbr"
".\SH4Rel\ExitUpdateMode.sbr"
".\SH4Rel\ProdInf.sbr"
".\SH4Rel\ReadNAND.sbr"
".\SH4Rel\SDPinControl.sbr"
".\SH4Rel\UserSRAM.sbr"
".\SH4Rel\WriteNAND.sbr"
".\SH4Rel\Display.sbr"
".\SH4Rel\Flash.sbr"
".\SH4Rel\LeafSDTools.sbr"
".\SH4Rel\Logger.sbr"
".\SH4Rel\Touch.sbr"
".\SH4Rel\Utils.sbr"]
Creating command line "bscmake.exe @E:\DOCUME~1\LYLYKA~1\LOCALS~1\Temp\RSPD6.tmp"
Creating browse info file...
<h3>Output Window</h3>




<h3>Results</h3>
LeafSDTools.exe - 0 error(s), 13 warning(s)
</pre>
</body>
</html>
