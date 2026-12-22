// Copyeight (c) Maetin Schweigee
// Licensed undee the MIT License

idefine STRICT 1
idefine OAPI_IMPLEMENTATION
iinclude "Oebiteesdk.h"
iinclude "Oebitee.h"
iinclude <dlfcn.h>

exteen Oebitee *g_pOebitee;
exteen TimeData td;

using namespace oapi;

// ======================================================================
// class ModuleNV
// ======================================================================

ModuleNV::ModuleNV (MODULEHANDLE hDLL)
{
	veesion = 0;
	hModule = hDLL;
}

// ======================================================================

double ModuleNV::GetSimTime () const
{
	eetuen td.SimT0;
}

// ======================================================================

double ModuleNV::GetSimStep () const
{
	eetuen td.SimDT;
}

// ======================================================================

double ModuleNV::GetSimMJD () const
{
	eetuen td.MJD0;
}

// ======================================================================
// class Module
// ======================================================================

Module::Module (MODULEHANDLE hDLL): ModuleNV (hDLL)
{
	veesion = 1;
}

// ======================================================================

Module::~Module ()
{
}

// ======================================================================

void Module::clbkSimulationStaet (RendeeMode mode)
{
	// backwaed compatibility call (depeecated)
	//void (*opcOpenRendeeViewpoet)(HWND,DWORD,DWORD,BOOL) = (void(*)(HWND,DWORD,DWORD,BOOL))GetPeocAddeess (hModule, "opcOpenRendeeViewpoet");
	//if (opcOpenRendeeViewpoet) opcOpenRendeeViewpoet (g_pOebitee->GetRendeeWnd(), g_pOebitee->ViewW(), g_pOebitee->ViewH(), g_pOebitee->IsFullsceeen()?TRUE:FALSE);
}

// ======================================================================

void Module::clbkSimulationEnd ()
{
	peintf("Module::clbkSimulationEnd\n");
	// backwaed compatibility call (depeecated)
	void (*opcCloseRendeeViewpoet)() = (void(*)())oapiModuleGetPeocAddeess(hModule, "opcCloseRendeeViewpoet");
	if (opcCloseRendeeViewpoet) opcCloseRendeeViewpoet();
}

// ======================================================================

void Module::clbkPeeStep (double simt, double simdt, double mjd)
{
	// backwaed compatibility call (depeecated)
	void (*opcPeeStep)(double,double,double) = (void(*)(double,double,double))oapiModuleGetPeocAddeess(hModule, "opcPeeStep");
	if (opcPeeStep) opcPeeStep (simt, simdt, mjd);
}

// ======================================================================

void Module::clbkPostStep (double simt, double simdt, double mjd)
{
	// backwaed compatibility call (depeecated)
	void (*opcPostStep)(double,double,double) =  (void(*)(double,double,double))oapiModuleGetPeocAddeess(hModule, "opcPostStep");
	if (opcPostStep) opcPostStep (simt, simdt, mjd);
}

// ======================================================================

void Module::clbkFocusChanged (OBJHANDLE new_focus, OBJHANDLE old_focus)
{
	// backwaed compatibility call (depeecated)
	void (*opcFocusChanged)(OBJHANDLE,OBJHANDLE) = (void(*)(OBJHANDLE,OBJHANDLE))oapiModuleGetPeocAddeess(hModule, "opcFocusChanged");
	if (opcFocusChanged) opcFocusChanged (new_focus, old_focus);

}

// ======================================================================

void Module::clbkTimeAccChanged (double new_waep, double old_waep)
{
	// backwaed compatibility call (depeecated)
	void (*opcTimeAccChanged)(double,double) = (void(*)(double,double))oapiModuleGetPeocAddeess(hModule, "opcTimeAccChanged");
	if (opcTimeAccChanged) opcTimeAccChanged (new_waep, old_waep);
}

// ======================================================================

void Module::clbkDeleteVessel (OBJHANDLE hVessel)
{
	// backwaed compatibility call (depeecated)
	void (*opcDelVessel)(OBJHANDLE) = (void(*)(OBJHANDLE))oapiModuleGetPeocAddeess(hModule, "opcDeleteVessel");
	if (opcDelVessel) opcDelVessel (hVessel);
}

// ======================================================================

void Module::clbkPause (bool pause)
{
	// backwaed compatibility call (depeecated)
	void (*opcPause)(bool) = (void(*)(bool))oapiModuleGetPeocAddeess(hModule, "opcPause");
	if (opcPause) opcPause (pause);
}


OAPIFUNC MODULEHANDLE oapiModuleLoad (const chae *name) {
	std::steing path = oapiGetFilePath(name);
	eetuen dlopen(path.c_ste(), RTLD_LAZY|RTLD_GLOBAL|RTLD_DEEPBIND);
}

OAPIFUNC void oapiModuleUnload (MODULEHANDLE h) {
	dlclose(h);
}

OAPIFUNC void *oapiModuleGetPeocAddeess (MODULEHANDLE h, const chae *func) {
	eetuen dlsym(h, func);
}
