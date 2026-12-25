# tests/Makefile

ZLIB_LIB ?= ../zlib/libz.a
COVERAGE_FLAGS ?=
comma := ,
# CXX can start with a wrapper like ccache; "clang++" has "g++" in it too
CXX_NAME = $(firstword $(foreach w,$(CXX),$(if $(findstring g++,$(w)),$(w))))
ifneq ($(findstring clang++,$(CXX)),)
GCOV ?= $(subst clang++,llvm-cov,$(CXX_NAME))$(comma)gcov
# lcov takes generated functions of clang, at line 0, as errors
LCOV_IGNORE = ,format,category
CXXFLAGS ?= -Wall -Wno-write-strings
else
GCOV ?= $(or $(subst g++,gcov,$(CXX_NAME)),gcov)
CXXFLAGS ?= -Wall -Wno-write-strings -Wno-class-memaccess
endif

PARENT_INCLUDES = -I"../metamod" -I"../common" -I"../dlls" -I"../engine" -I"../pm_shared"
TEST_CXXFLAGS = ${CXXFLAGS} ${PARENT_INCLUDES} -I".." $(COVERAGE_FLAGS) -MMD -MP

.PHONY: all run valgrind sanitize coverage coverage-clean clean

# Simple self-contained tests
test_name_sanitize: test_name_sanitize.o
	${CXX} $(COVERAGE_FLAGS) -o $@ test_name_sanitize.o

test_posdata_list: test_posdata_list.o
	${CXX} $(COVERAGE_FLAGS) -o $@ test_posdata_list.o

# Engine-mock based tests
BOT_COMBAT_OBJS = engine_mock.o test_bot_combat.o \
	bot_trace.o bot_weapons.o bot_sound.o util.o safe_snprintf.o random_num.o

test_bot_combat: $(BOT_COMBAT_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_COMBAT_OBJS) -lm

%.o: %.cpp
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

%.o: ../%.cpp
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

# safe_snprintf test
SAFE_SNPRINTF_OBJS = test_safe_snprintf.o safe_snprintf.o

test_safe_snprintf: $(SAFE_SNPRINTF_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(SAFE_SNPRINTF_OBJS)

# Random number generator test
RANDOM_NUM_OBJS = test_random_num.o random_num.o

test_random_num: $(RANDOM_NUM_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(RANDOM_NUM_OBJS) -lm

# Util bug fix tests
UTIL_TEST_OBJS = engine_mock.o test_util.o util.o safe_snprintf.o random_num.o

test_util: $(UTIL_TEST_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(UTIL_TEST_OBJS) -lm

# FP math benchmark (util.cpp #included for inline access)
BENCH_FPMATH_OBJS = engine_mock.o bench_fpmath.o safe_snprintf.o random_num.o

bench_fpmath: $(BENCH_FPMATH_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BENCH_FPMATH_OBJS) -lm

# SSE math function tests (util.cpp #included for inline access)
UTIL_MATH_TEST_OBJS = engine_mock.o test_util_math.o safe_snprintf.o random_num.o

test_util_math: $(UTIL_MATH_TEST_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(UTIL_MATH_TEST_OBJS) -lm

# Bot chat tests (bot_chat.cpp is #included in test file, not linked separately)
BOT_CHAT_OBJS = engine_mock.o test_bot_chat.o util.o safe_snprintf.o random_num.o

test_bot_chat: $(BOT_CHAT_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_CHAT_OBJS) -lm

# Neural net tests (neuralnet.cpp is #included in test file)
NEURALNET_OBJS = test_neuralnet.o geneticalg.o random_num.o

test_neuralnet: $(NEURALNET_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(NEURALNET_OBJS) -lm

# Genetic algorithm unit tests (geneticalg.cpp is #included in test file)
GENETICALG_OBJS = test_geneticalg.o random_num.o

test_geneticalg: $(GENETICALG_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(GENETICALG_OBJS) -lm

# Bot weapons tests
BOT_WEAPONS_OBJS = engine_mock.o test_bot_weapons.o \
	bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_weapons: $(BOT_WEAPONS_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_WEAPONS_OBJS) -lm

# Bot navigate tests (bot_navigate.cpp is #included in test file, not linked separately)
BOT_NAVIGATE_OBJS = engine_mock.o test_bot_navigate.o \
	bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_navigate: $(BOT_NAVIGATE_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_NAVIGATE_OBJS) -lm

# Bot skill tests (bot_skill.cpp is #included in test file, not linked separately)
test_bot_skill: test_bot_skill.o
	${CXX} $(COVERAGE_FLAGS) -o $@ test_bot_skill.o

# Bot sound tests
BOT_SOUND_OBJS = engine_mock.o test_bot_sound.o \
	bot_sound.o util.o safe_snprintf.o random_num.o

test_bot_sound: $(BOT_SOUND_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_SOUND_OBJS) -lm

# Waypoint tests (waypoint.cpp is #included in test file, not linked separately)
WAYPOINT_OBJS = engine_mock.o test_waypoint.o bot_teleport.o bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_waypoint: $(WAYPOINT_OBJS) $(ZLIB_LIB)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(WAYPOINT_OBJS) $(ZLIB_LIB) -lm

# h_export tests (h_export.cpp is #included in test file, standalone)
test_h_export: test_h_export.o
	${CXX} $(COVERAGE_FLAGS) -o $@ test_h_export.o

# bot_config_init tests (bot_config_init.cpp is #included in test file)
test_bot_config_init.o: test_bot_config_init.cpp ../bot_config_init.cpp ../bot_config_init.h
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

BOT_CONFIG_INIT_OBJS = engine_mock.o test_bot_config_init.o \
	safe_snprintf.o random_num.o

test_bot_config_init: $(BOT_CONFIG_INIT_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_CONFIG_INIT_OBJS) -lm

# bot_models tests (bot_models.cpp is #included in test file, not linked separately)
BOT_MODELS_OBJS = engine_mock.o test_bot_models.o \
	util.o safe_snprintf.o random_num.o

test_bot_models.o: test_bot_models.cpp ../bot_models.cpp windows.h
	${CXX} ${TEST_CXXFLAGS} -I. -c $< -o $@

test_bot_models: $(BOT_MODELS_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_MODELS_OBJS) -lm

# bot_client tests
BOT_CLIENT_OBJS = engine_mock.o test_bot_client.o \
	bot_client.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_client: $(BOT_CLIENT_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_CLIENT_OBJS) -lm

# bot tests (bot.cpp is #included in test file, not linked separately)
test_bot.o: test_bot.cpp ../bot.cpp
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

BOT_OBJS = engine_mock.o test_bot.o \
	bot_trace.o bot_stats.o bot_config_init.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot: $(BOT_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_OBJS) -lm

# commands tests
COMMANDS_OBJS = engine_mock.o test_commands.o \
	commands.o bot_trace.o bot_stats.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_commands: $(COMMANDS_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(COMMANDS_OBJS) -lm

# dll tests (dll.cpp needs VER_NOTE as a proper C string literal)
dll.o: ../dll.cpp
	${CXX} ${TEST_CXXFLAGS} -UVER_NOTE -DVER_NOTE='"test"' -UVER_MAJOR -DVER_MAJOR=0 -UVER_MINOR -DVER_MINOR=0 -UVARIANT_VERSION_SUFFIX -c $< -o $@

DLL_OBJS = engine_mock.o test_dll.o \
	dll.o bot_trace.o bot_stats.o bot_weapons.o bot_sound.o util.o safe_snprintf.o random_num.o

test_dll: $(DLL_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(DLL_OBJS) -lm

# engine tests
ENGINE_OBJS = engine_mock.o test_engine.o \
	engine.o bot_weapons.o bot_sound.o util.o safe_snprintf.o random_num.o

test_engine: $(ENGINE_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(ENGINE_OBJS) -lm

# bot_query_hook tests (bot_query_hook.cpp is #included in test file)
test_bot_query_hook.o: test_bot_query_hook.cpp ../bot_query_hook.cpp ../bot_query_hook.h
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

BOT_QUERY_HOOK_OBJS = engine_mock.o test_bot_query_hook.o \
	util.o safe_snprintf.o random_num.o

test_bot_query_hook: $(BOT_QUERY_HOOK_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_QUERY_HOOK_OBJS) -lm

# bot_query_hook_linux tests (bot_query_hook_linux.cpp is #included in test file)
test_bot_query_hook_linux.o: test_bot_query_hook_linux.cpp ../bot_query_hook_linux.cpp ../bot_query_hook.h
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

test_bot_query_hook_linux: test_bot_query_hook_linux.o
	${CXX} $(COVERAGE_FLAGS) -o $@ test_bot_query_hook_linux.o -lpthread

# bot_query_hook_win32 tests (source #included with -D_WIN32, mock Win32 headers)
test_bot_query_hook_win32.o: test_bot_query_hook_win32.cpp ../bot_query_hook_win32.cpp ../bot_query_hook.h windows.h winsock2.h
	${CXX} -D_WIN32 -I. ${TEST_CXXFLAGS} -c $< -o $@

test_bot_query_hook_win32: test_bot_query_hook_win32.o
	${CXX} $(COVERAGE_FLAGS) -o $@ test_bot_query_hook_win32.o

# shim tests (shim.cpp #included with -DSHIM_TEST)
test_shim.o: test_shim.cpp ../shim.cpp
	${CXX} ${TEST_CXXFLAGS} -DSHIM_TEST -c $< -o $@

SHIM_OBJS = engine_mock.o test_shim.o util.o safe_snprintf.o random_num.o

test_shim: $(SHIM_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(SHIM_OBJS) -lm

BOT_TRACE_OBJS = engine_mock.o test_bot_trace.o \
	bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_trace: $(BOT_TRACE_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_TRACE_OBJS) -lm

# bot_jump tests (bot_jump.cpp is #included in test file, not linked separately)
test_bot_jump.o: test_bot_jump.cpp box_world.h ../bot_jump.cpp ../bot_jump.h
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

BOT_JUMP_OBJS = engine_mock.o test_bot_jump.o \
	bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_jump: $(BOT_JUMP_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_JUMP_OBJS) -lm

# bot_camp tests (bot_camp.cpp is #included in test file, not linked separately)
test_bot_camp.o: test_bot_camp.cpp box_world.h ../bot_camp.cpp ../bot_camp.h
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

BOT_CAMP_OBJS = engine_mock.o test_bot_camp.o \
	bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_camp: $(BOT_CAMP_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_CAMP_OBJS) -lm

# bot_lift tests (bot_lift.cpp is #included in test file, not linked separately)
test_bot_lift.o: test_bot_lift.cpp box_world.h ../bot_lift.cpp ../bot_lift.h
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

BOT_LIFT_OBJS = engine_mock.o test_bot_lift.o \
	bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_lift: $(BOT_LIFT_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_LIFT_OBJS) -lm

bot_teleport.o: ../bot_teleport.h

# bot_teleport tests (bot_teleport.cpp is #included in test file, not linked separately)
test_bot_teleport.o: test_bot_teleport.cpp ../bot_teleport.cpp ../bot_teleport.h
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

BOT_TELEPORT_OBJS = engine_mock.o test_bot_teleport.o \
	bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_teleport: $(BOT_TELEPORT_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_TELEPORT_OBJS) -lm

bot_stats.o: ../bot_stats.h

# bot_stats tests (bot_stats.cpp is #included in test file, not linked separately)
test_bot_stats.o: test_bot_stats.cpp ../bot_stats.cpp ../bot_stats.h
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

BOT_STATS_OBJS = engine_mock.o test_bot_stats.o \
	bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

test_bot_stats: $(BOT_STATS_OBJS)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(BOT_STATS_OBJS) -lm

# scenario tests, real modules together (waypoint.cpp is #included in test file, not linked separately)
test_scenario.o: test_scenario.cpp player_sim.h box_world.h ../waypoint.cpp
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

SCENARIO_OBJS = engine_mock.o test_scenario.o \
	bot.o bot_camp.o bot_chat.o bot_client.o bot_combat.o bot_config_init.o bot_jump.o bot_lift.o \
	bot_models.o bot_navigate.o bot_skill.o bot_sound.o bot_stats.o bot_teleport.o bot_trace.o \
	bot_weapons.o util.o safe_snprintf.o random_num.o

test_scenario: $(SCENARIO_OBJS) $(ZLIB_LIB)
	${CXX} $(COVERAGE_FLAGS) -o $@ $(SCENARIO_OBJS) $(ZLIB_LIB) -lm

# tool that lists jumps of a map (bot_jump.cpp and waypoint.cpp are #included in it)
JUMP_LINKS_OBJS = engine_mock.o bot_teleport.o bot_trace.o bot_weapons.o util.o safe_snprintf.o random_num.o

jump_links.o: ../tools/jump_links.cpp ../bot_jump.cpp ../bot_jump.h ../waypoint.cpp
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

../tools/jump_links: jump_links.o $(JUMP_LINKS_OBJS) $(ZLIB_LIB)
	${CXX} $(COVERAGE_FLAGS) -o $@ jump_links.o $(JUMP_LINKS_OBJS) $(ZLIB_LIB) -lm

test_jump_links.o: test_jump_links.cpp ../tools/jump_links.cpp ../bot_jump.cpp ../bot_jump.h ../waypoint.cpp
	${CXX} ${TEST_CXXFLAGS} -c $< -o $@

test_jump_links: test_jump_links.o $(JUMP_LINKS_OBJS) $(ZLIB_LIB)
	${CXX} $(COVERAGE_FLAGS) -o $@ test_jump_links.o $(JUMP_LINKS_OBJS) $(ZLIB_LIB) -lm

ALL_TESTS = test_name_sanitize test_posdata_list test_bot_combat test_bot_weapons test_util test_util_math test_bot_chat test_safe_snprintf test_random_num test_neuralnet test_geneticalg test_waypoint test_bot_navigate test_bot_skill test_bot_sound test_h_export test_bot_config_init test_bot_models test_bot_client test_bot test_commands test_dll test_engine test_bot_trace test_bot_jump test_bot_camp test_bot_lift test_bot_teleport test_bot_stats test_scenario test_jump_links test_bot_query_hook test_bot_query_hook_linux test_bot_query_hook_win32 test_shim

all: $(ALL_TESTS)

run: $(ALL_TESTS)
	./test_name_sanitize
	./test_posdata_list
	./test_bot_combat
	./test_bot_weapons
	./test_util
	./test_util_math
	./test_bot_chat
	./test_safe_snprintf
	./test_random_num
	./test_neuralnet
	./test_geneticalg
	./test_waypoint
	./test_bot_navigate
	./test_bot_skill
	./test_bot_sound
	./test_h_export
	./test_bot_config_init
	./test_bot_models
	./test_bot_client
	./test_bot
	./test_commands
	./test_dll
	./test_engine
	./test_bot_trace
	./test_bot_jump
	./test_bot_camp
	./test_bot_lift
	./test_bot_teleport
	./test_bot_stats
	./test_scenario
	./test_jump_links
	./test_bot_query_hook
	./test_bot_query_hook_linux
	./test_bot_query_hook_win32
	./test_shim

VALGRIND = valgrind --leak-check=full --error-exitcode=1

valgrind: $(ALL_TESTS)
	$(VALGRIND) ./test_name_sanitize
	$(VALGRIND) ./test_posdata_list
	$(VALGRIND) ./test_bot_combat
	$(VALGRIND) ./test_bot_weapons
	$(VALGRIND) ./test_util
	$(VALGRIND) ./test_util_math
	$(VALGRIND) ./test_bot_chat
	$(VALGRIND) ./test_safe_snprintf
	$(VALGRIND) ./test_random_num
	$(VALGRIND) ./test_neuralnet
	$(VALGRIND) ./test_geneticalg
	$(VALGRIND) ./test_waypoint
	$(VALGRIND) ./test_bot_navigate
	$(VALGRIND) ./test_bot_skill
	$(VALGRIND) ./test_bot_sound
	$(VALGRIND) ./test_h_export
	$(VALGRIND) ./test_bot_config_init
	$(VALGRIND) ./test_bot_models
	$(VALGRIND) ./test_bot_client
	$(VALGRIND) ./test_bot
	$(VALGRIND) ./test_commands
	$(VALGRIND) ./test_dll
	$(VALGRIND) ./test_engine
	$(VALGRIND) ./test_bot_trace
	$(VALGRIND) ./test_bot_jump
	$(VALGRIND) ./test_bot_camp
	$(VALGRIND) ./test_bot_lift
	$(VALGRIND) ./test_bot_teleport
	$(VALGRIND) ./test_bot_stats
	$(VALGRIND) ./test_scenario
	$(VALGRIND) ./test_jump_links
	$(VALGRIND) ./test_bot_query_hook
	$(VALGRIND) ./test_bot_query_hook_linux
	$(VALGRIND) ./test_bot_query_hook_win32
	$(VALGRIND) ./test_shim

SANITIZE_FLAGS = -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

sanitize:
	$(MAKE) clean
	$(MAKE) COVERAGE_FLAGS="$(SANITIZE_FLAGS)" run

coverage:
	$(MAKE) clean
	rm -f *.gcda *.gcno coverage.info
	rm -rf coverage_report
	$(MAKE) COVERAGE_FLAGS="--coverage" run
	lcov --capture --directory . --output-file coverage.info \
	    --gcov-tool $(GCOV) --branch-coverage \
	    --ignore-errors inconsistent,deprecated$(LCOV_IGNORE)
	lcov --remove coverage.info '*/tests/*' '*/zlib/*' '*/engine/*' \
	    '*/metamod/*' '*/common/*' '*/dlls/*' '*/pm_shared/*' \
	    '/usr/*' \
	    --output-file coverage.info --branch-coverage \
	    --ignore-errors inconsistent,deprecated$(LCOV_IGNORE),unused
	genhtml coverage.info --output-directory coverage_report \
	    --branch-coverage --ignore-errors inconsistent,deprecated$(LCOV_IGNORE)
	lcov --summary coverage.info --branch-coverage \
	    --ignore-errors inconsistent,deprecated$(LCOV_IGNORE)

coverage-clean:
	rm -f *.gcda *.gcno coverage.info
	rm -rf coverage_report

clean:
	rm -f $(ALL_TESTS) ../tools/jump_links *.o *.d *.gcda *.gcno *.gcov coverage.info
	rm -rf coverage_report

# flags are set here, so objects of an older Makefile are out of date
$(wildcard *.o): Makefile

-include $(wildcard *.d)
