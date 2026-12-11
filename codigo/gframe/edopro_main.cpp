#include "compiler_features.h"
#include "cli_args.h"
#include "text_types.h"
#include "repo_cloner.h"

#if EDOPRO_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <Tchar.h> //_tmain
#define real_main _tmain
#include "winmain.inl"
#elif (EDOPRO_IOS || EDOPRO_ANDROID)
#define real_main edopro_main
#else
#define real_main main
#endif //EDOPRO_WINDOWS
#if EDOPRO_POSIX
#include <clocale>
#include <unistd.h>
#include <signal.h>
#endif //EDOPRO_POSIX

args_t cli_args;
int edopro_main(const args_t& cli_args);

namespace {
auto GetOption(epro::path_stringview option) {
	if(option.size() == 1) {
		switch(option.front()) {
		case EPRO_TEXT('C'): return LAUNCH_PARAM::WORK_DIR;
		case EPRO_TEXT('m'): return LAUNCH_PARAM::MUTE;
		case EPRO_TEXT('l'): return LAUNCH_PARAM::CHANGELOG;
		case EPRO_TEXT('D'): return LAUNCH_PARAM::DISCORD;
		case EPRO_TEXT('u'): return LAUNCH_PARAM::OVERRIDE_UPDATE_URL;
		case EPRO_TEXT('r'): return LAUNCH_PARAM::REPOS_READ_ONLY;
		case EPRO_TEXT('c'): return LAUNCH_PARAM::ONLY_CLONE_REPOS;
		default: return LAUNCH_PARAM::COUNT;
		}
	}
	if(option == EPRO_TEXT("i-want-to-be-admin"sv))
		return LAUNCH_PARAM::WANTS_TO_RUN_AS_ADMIN;
	return LAUNCH_PARAM::COUNT;
}

auto ParseArguments(int argc, epro::path_char* argv[]) {
	args_t res;
	for(int i = 1; i < argc; ++i) {
		epro::path_stringview parameter = argv[i];
		if(parameter.size() < 2)
			break;
		if(parameter[0] == EPRO_TEXT('-')) {
			auto launch_param = GetOption(parameter.substr(1));
			if(launch_param == LAUNCH_PARAM::COUNT)
				continue;
			epro::path_stringview argument;
			if(i + 1 < argc) {
				const auto* next = argv[i + 1];
				if(next[0] != EPRO_TEXT('-')) {
					argument = next;
					i++;
				}
			}
			res[launch_param] = {true,  argument};
			continue;
		}
	}
	return res;
}
}

#include <cstdio>
#include <ctime>
#include <exception>
#include <string>
#if EDOPRO_WINDOWS
#include <Windows.h>
// Fino: si algo revienta (en cualquier hilo), anotar que fue en error.log antes de cerrar
LPTOP_LEVEL_EXCEPTION_FILTER fino_filtro_anterior = nullptr;
LONG WINAPI FinoAnotarCierre(EXCEPTION_POINTERS* ep) {
	std::string msg = "codigo " + std::to_string((unsigned long)ep->ExceptionRecord->ExceptionCode);
	char dir[32];
	std::snprintf(dir, sizeof(dir), " en %p", ep->ExceptionRecord->ExceptionAddress);
	msg += dir;
	{
		const auto* rec = ep->ExceptionRecord;
		if(rec->ExceptionCode == 0xE06D7363 && rec->NumberParameters >= 3) { // excepcion de C++
			auto obj = (char*)rec->ExceptionInformation[1];
			auto info = (const int*)rec->ExceptionInformation[2];
			auto tipos = (const int*)(uintptr_t)info[3];
			const int n = tipos[0];
			bool es_std = false;
			int desplaz = 0;
			std::string nombres;
			for(int k = 0; k < n; ++k) {
				auto ct = (const int*)(uintptr_t)tipos[1 + k];
				const char* nom = (const char*)(uintptr_t)ct[1] + 8;
				nombres += std::string(" ") + nom;
				if(std::string(nom) == ".?AVexception@std@@") {
					es_std = true;
					desplaz = ct[2];
				}
			}
			msg += " | tipos:" + nombres;
			if(es_std && obj)
				msg += std::string(" | mensaje: ") + reinterpret_cast<std::exception*>(obj + desplaz)->what();
		}
		void* pila[24];
		const auto cuantos = CaptureStackBackTrace(0, 24, pila, nullptr);
		const auto base = (uintptr_t)GetModuleHandle(nullptr);
		msg += " | pila(exe+):";
		for(int k = 0; k < cuantos; ++k) {
			char b[24];
			const auto a = (uintptr_t)pila[k];
			if(a > base && a < base + 0x4000000)
				std::snprintf(b, sizeof(b), " %x", (unsigned)(a - base));
			else
				std::snprintf(b, sizeof(b), " .");
			msg += b;
		}
	}
	if(FILE* f = std::fopen("error.log", "a")) {
		const std::time_t t = std::time(nullptr);
		char fecha[32];
		std::strftime(fecha, sizeof(fecha), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
		std::fprintf(f, "[%s] [Fino] Cierre: %s\n", fecha, msg.c_str());
		std::fclose(f);
	}
	if(fino_filtro_anterior)
		return fino_filtro_anterior(ep);
	return EXCEPTION_CONTINUE_SEARCH;
}
#endif
extern "C" int real_main(int argc, epro::path_char** argv) {
#if EDOPRO_POSIX
	setlocale(LC_CTYPE, "UTF-8");
	struct sigaction sa;
	sa.sa_handler = SIG_IGN;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	(void)sigaction(SIGCHLD, &sa, 0);
#endif //EDOPRO_POSIX
	cli_args = ParseArguments(argc, argv);
	if(cli_args[ONLY_CLONE_REPOS].enabled)
		return repo_cloner_main(cli_args);
	return edopro_main(cli_args);
}
