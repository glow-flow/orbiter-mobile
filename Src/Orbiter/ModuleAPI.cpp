// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#define STRICT 1
#define OAPI_IMPLEMENTATION
#include "Orbitersdk.h"
#include "Orbiter.h"
#include <dlfcn.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

extern Orbiter *g_pOrbiter;
extern TimeData td;

using namespace oapi;

// ======================================================================
// class ModuleNV
// ======================================================================

ModuleNV::ModuleNV (MODULEHANDLE hDLL)
{
	version = 0;
	hModule = hDLL;
}

// ======================================================================

double ModuleNV::GetSimTime () const
{
	return td.SimT0;
}

// ======================================================================

double ModuleNV::GetSimStep () const
{
	return td.SimDT;
}

// ======================================================================

double ModuleNV::GetSimMJD () const
{
	return td.MJD0;
}

// ======================================================================
// class Module
// ======================================================================

Module::Module (MODULEHANDLE hDLL): ModuleNV (hDLL)
{
	version = 1;
}

// ======================================================================

Module::~Module ()
{
}

// ======================================================================

void Module::clbkSimulationStart (RenderMode mode)
{
	// backward compatibility call (deprecated)
	//void (*opcOpenRenderViewport)(HWND,DWORD,DWORD,BOOL) = (void(*)(HWND,DWORD,DWORD,BOOL))GetProcAddress (hModule, "opcOpenRenderViewport");
	//if (opcOpenRenderViewport) opcOpenRenderViewport (g_pOrbiter->GetRenderWnd(), g_pOrbiter->ViewW(), g_pOrbiter->ViewH(), g_pOrbiter->IsFullscreen()?TRUE:FALSE);
}

// ======================================================================

void Module::clbkSimulationEnd ()
{
	printf("Module::clbkSimulationEnd\n");
	// backward compatibility call (deprecated)
	void (*opcCloseRenderViewport)() = (void(*)())oapiModuleGetProcAddress(hModule, "opcCloseRenderViewport");
	if (opcCloseRenderViewport) opcCloseRenderViewport();
}

// ======================================================================

void Module::clbkPreStep (double simt, double simdt, double mjd)
{
	// backward compatibility call (deprecated)
	void (*opcPreStep)(double,double,double) = (void(*)(double,double,double))oapiModuleGetProcAddress(hModule, "opcPreStep");
	if (opcPreStep) opcPreStep (simt, simdt, mjd);
}

// ======================================================================

void Module::clbkPostStep (double simt, double simdt, double mjd)
{
	// backward compatibility call (deprecated)
	void (*opcPostStep)(double,double,double) =  (void(*)(double,double,double))oapiModuleGetProcAddress(hModule, "opcPostStep");
	if (opcPostStep) opcPostStep (simt, simdt, mjd);
}

// ======================================================================

void Module::clbkFocusChanged (OBJHANDLE new_focus, OBJHANDLE old_focus)
{
	// backward compatibility call (deprecated)
	void (*opcFocusChanged)(OBJHANDLE,OBJHANDLE) = (void(*)(OBJHANDLE,OBJHANDLE))oapiModuleGetProcAddress(hModule, "opcFocusChanged");
	if (opcFocusChanged) opcFocusChanged (new_focus, old_focus);

}

// ======================================================================

void Module::clbkTimeAccChanged (double new_warp, double old_warp)
{
	// backward compatibility call (deprecated)
	void (*opcTimeAccChanged)(double,double) = (void(*)(double,double))oapiModuleGetProcAddress(hModule, "opcTimeAccChanged");
	if (opcTimeAccChanged) opcTimeAccChanged (new_warp, old_warp);
}

// ======================================================================

void Module::clbkDeleteVessel (OBJHANDLE hVessel)
{
	// backward compatibility call (deprecated)
	void (*opcDelVessel)(OBJHANDLE) = (void(*)(OBJHANDLE))oapiModuleGetProcAddress(hModule, "opcDeleteVessel");
	if (opcDelVessel) opcDelVessel (hVessel);
}

// ======================================================================

void Module::clbkPause (bool pause)
{
	// backward compatibility call (deprecated)
	void (*opcPause)(bool) = (void(*)(bool))oapiModuleGetProcAddress(hModule, "opcPause");
	if (opcPause) opcPause (pause);
}


OAPIFUNC MODULEHANDLE oapiModuleLoad (const char *name) {
#ifdef __ANDROID__
	if (!name || !name[0]) return nullptr;
	std::string s(name);
	size_t slash = s.find_last_of("/\\");
	std::string base = (slash != std::string::npos) ? s.substr(slash + 1) : s;
	if (base.empty() || base == "." || base == "..") return nullptr;
	if (void *h = dlopen(base.c_str(), RTLD_LAZY | RTLD_GLOBAL)) return h;
	const char *err1 = dlerror();
	if (base.rfind("lib", 0) != 0) {
		std::string prefixed = "lib" + base;
		if (void *h = dlopen(prefixed.c_str(), RTLD_LAZY | RTLD_GLOBAL)) return h;
		const char *err2 = dlerror();
		__android_log_print(ANDROID_LOG_ERROR, "OrbiterModule",
			"oapiModuleLoad(%s) failed: %s / %s", name, err1 ? err1 : "?", err2 ? err2 : "?");
	} else {
		__android_log_print(ANDROID_LOG_ERROR, "OrbiterModule",
			"oapiModuleLoad(%s) failed: %s", name, err1 ? err1 : "?");
	}
	return nullptr;
#else
	if (!name || !name[0]) return nullptr;
	std::string path = oapiGetFilePath(name);
#ifdef RTLD_DEEPBIND
	return dlopen(path.c_str(), RTLD_LAZY|RTLD_GLOBAL|RTLD_DEEPBIND);
#else
	return dlopen(path.c_str(), RTLD_LAZY|RTLD_GLOBAL);
#endif
#endif
}

OAPIFUNC void oapiModuleUnload (MODULEHANDLE h) {
	if (!h) return;
	dlclose(h);
}

OAPIFUNC void *oapiModuleGetProcAddress (MODULEHANDLE h, const char *func) {
	if (!h || !func) return nullptr;
	return dlsym(h, func);
}
