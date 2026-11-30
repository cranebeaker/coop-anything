import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolIterator;
import ghidra.program.model.symbol.SymbolTable;
import ghidra.program.model.symbol.SymbolType;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * Find story/mission related Lua C functions by name patterns.
 *
 * Three sources are merged:
 *   1. symbols in the program database (a debug build would name them)
 *   2. xrefs to the mission function name strings (a retail build keeps the
 *      names as data, the luaL_Reg table refers to them)
 *   3. the luaL_Reg tables themselves (a name pointer followed by a code
 *      pointer in a data block)
 *
 * Ghidra 12.1.4 API notes:
 *   - SymbolTable.getSymbols(String) returns a SymbolIterator, not an array
 *   - SymbolType has no isClass()/isLabel(); compare against the constants
 *   - Memory.findBytes takes masks and a monitor:
 *     findBytes(Address, byte[], byte[] masks, boolean forward, TaskMonitor)
 *   - MemoryBlock.isReadable() does not exist, it is isRead()
 */
public class FindMissionFunctions extends GhidraScript {

    private PrintWriter out;
    private List<FoundFunction> found = new ArrayList<>();

    // Known function names from the shipped Mafia II DE scripts
    private static final String[] MISSION_KEYWORDS = {
        "SetMissionState", "QuestSetCustomState", "ObjectiveActivate",
        "RequestCheckpointSave", "RequestMissionSave", "Retry",
        "ShowMissionRestart", "ShowMissionComplete",
        "SetCurrentStoryId", "SetCurrentAct", "SetCurrentSubAct",
        "GameOver", "CityTransfer", "EnableSaveLogic",
        "QuestSetActive", "QuestSetFinished",
        "AddQuestChapter", "AddQuestObjective", "AddSecondaryObjective",
        "UpdateSimpleObjective", "UpdateRolloverDateAndImage",
        "RegisterVehicleDirect", "RegisterIconEntityDirect",
        "CreateScriptActorAction", "ModifyGameTime", "SetRespawnPosDir",
        "ShowTitleCard", "HideTitleCard", "OpenScotchTutorial",
        "AcceptMissionRestart", "GetMissionTime", "GetActivePlayer",
        "CrossedCheckPoint", "SetActivePlayer", "SetPlayerControlEnabled",
        "GetPlayerActor", "CreatePlayerActor", "SpawnPlayerActor"
    };

    private static final String[] CLASS_KEYWORDS = {
        "C_GameDirector", "C_QuestManager", "C_MissionManager",
        "C_PlotlinesManager", "C_DialogStateManager", "C_JournalManager",
        "C_StreamingWorldState", "C_PoliceForce", "C_TrafficSystem",
        "C_AISystem", "C_SaveManager", "C_SaveSystem",
        "C_ScriptWrapperGame", "C_ScriptWrapper", "C_ScriptMachineWrapper",
        "C_ScriptGameMachineWrapper", "C_SDSScriptMachineManager",
        "GameDirector", "QuestManager", "MissionManager", "ScriptWrapper"
    };

    public static class FoundFunction {
        String name;
        Address address;
        String source; // "symbol", "string_ref", "lua_reg"
        String details;
    }

    @Override
    protected void run() throws Exception {
        String outputPath = getScriptArgs().length > 0 ? getScriptArgs()[0] : defaultOut("mission_functions");
        out = new PrintWriter(new FileWriter(outputPath));

        println("Searching for mission/story functions...");

        searchBySymbolNames();
        searchByStringReferences();
        searchInLuaRegTables();

        deduplicate();

        println("Found " + found.size() + " mission-related functions");
        writeJSON();
        out.close();
        println("Results written to " + outputPath);
    }

    private void searchBySymbolNames() {
        SymbolTable symTab = currentProgram.getSymbolTable();
        for (String kw : MISSION_KEYWORDS) {
            SymbolIterator it = symTab.getSymbols(kw);
            while (it.hasNext()) {
                Symbol s = it.next();
                Address addr = s.getAddress();
                Function func = getFunctionContaining(addr);
                if (func != null) {
                    FoundFunction f = new FoundFunction();
                    f.name = func.getName();
                    f.address = func.getEntryPoint();
                    f.source = "symbol";
                    f.details = "Symbol: " + s.getName();
                    found.add(f);
                }
            }
        }
        // Also search class keywords
        for (String kw : CLASS_KEYWORDS) {
            SymbolIterator it = symTab.getSymbols(kw);
            while (it.hasNext()) {
                Symbol s = it.next();
                SymbolType type = s.getSymbolType();
                if (type == SymbolType.CLASS || type == SymbolType.LABEL) {
                    FoundFunction f = new FoundFunction();
                    f.name = s.getName();
                    f.address = s.getAddress();
                    f.source = "symbol";
                    f.details = "Class/Label: " + s.getName();
                    found.add(f);
                }
            }
        }
    }

    private void searchByStringReferences() throws Exception {
        Memory mem = currentProgram.getMemory();
        Set<String> searched = new HashSet<>();

        for (String kw : MISSION_KEYWORDS) {
            if (!searched.add(kw)) continue;

            byte[] kwBytes = kw.getBytes();
            Address addr = mem.findBytes(currentProgram.getMinAddress(), kwBytes, null, true, monitor);
            while (addr != null) {
                monitor.checkCancelled();
                var xrefs = currentProgram.getReferenceManager().getReferencesTo(addr);
                while (xrefs.hasNext()) {
                    var xref = xrefs.next();
                    Function func = getFunctionContaining(xref.getFromAddress());
                    if (func != null) {
                        FoundFunction f = new FoundFunction();
                        f.name = func.getName();
                        f.address = func.getEntryPoint();
                        f.source = "string_ref";
                        f.details = "References string: " + kw;
                        found.add(f);
                    }
                }
                Address next = addr.add(kwBytes.length);
                if (next == null) break;
                addr = mem.findBytes(next, kwBytes, null, true, monitor);
            }
        }
    }

    private void searchInLuaRegTables() throws Exception {
        Memory mem = currentProgram.getMemory();

        for (MemoryBlock block : mem.getBlocks()) {
            if (!block.isRead() || !block.isInitialized()) continue;
            if (block.isExecute()) continue;

            long size = block.getSize();
            if (size <= 0) continue;
            Address start = block.getStart();
            Address end = start.add(size - 16);

            Address addr = start;
            while (addr.compareTo(end) <= 0) {
                monitor.checkCancelled();

                long namePtrVal = readPointer(addr);
                long funcPtrVal = readPointer(addr.add(8));

                if (namePtrVal != 0 && funcPtrVal != 0) {
                    Address namePtr = toAddr(namePtrVal);
                    Address funcPtr = toAddr(funcPtrVal);

                    if (mem.contains(namePtr) && mem.contains(funcPtr)) {
                        String funcName = readString(namePtr, 64);
                        if (funcName != null) {
                            for (String kw : MISSION_KEYWORDS) {
                                if (funcName.contains(kw)) {
                                    Function func = getFunctionAt(funcPtr);
                                    FoundFunction f = new FoundFunction();
                                    f.name = func != null ? func.getName() : ("sub_" + funcPtr);
                                    f.address = func != null ? func.getEntryPoint() : funcPtr;
                                    f.source = "lua_reg";
                                    f.details = "Lua reg entry: " + funcName;
                                    found.add(f);
                                }
                            }
                        }
                    }
                }
                addr = addr.add(8);
            }
        }
    }

    private void deduplicate() {
        Set<String> seen = new HashSet<>();
        List<FoundFunction> unique = new ArrayList<>();
        for (FoundFunction f : found) {
            String key = f.address.toString() + "|" + f.name;
            if (seen.add(key)) {
                unique.add(f);
            }
        }
        found = unique;
    }

    private long readPointer(Address addr) {
        try {
            Memory mem = currentProgram.getMemory();
            if (mem.contains(addr)) {
                return mem.getLong(addr);
            }
        } catch (Exception e) {
            // ignore
        }
        return 0;
    }

    private String readString(Address addr, int maxLen) {
        try {
            Memory mem = currentProgram.getMemory();
            if (!mem.contains(addr)) return null;
            byte[] buf = new byte[maxLen];
            int len = mem.getBytes(addr, buf);
            if (len <= 0) return null;
            int strLen = 0;
            while (strLen < len && buf[strLen] != 0 && buf[strLen] >= 32 && buf[strLen] <= 126) {
                strLen++;
            }
            if (strLen < 2) return null;
            return new String(buf, 0, strLen);
        } catch (Exception e) {
            return null;
        }
    }

    private void writeJSON() {
        out.println("{");
        out.println("  \"functions\": [");
        for (int i = 0; i < found.size(); i++) {
            FoundFunction f = found.get(i);
            out.println("    {");
            out.println("      \"name\": \"" + escapeJSON(f.name) + "\",");
            out.println("      \"address\": \"" + f.address + "\",");
            out.println("      \"source\": \"" + escapeJSON(f.source) + "\",");
            out.println("      \"details\": \"" + escapeJSON(f.details) + "\"");
            out.println("    }" + (i < found.size() - 1 ? "," : ""));
        }
        out.println("  ]");
        out.println("}");
    }

    private String escapeJSON(String s) {
        return s.replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", "\\n").replace("\r", "\\r");
    }

    /** Default output file name, prefixed with the program name so that
     *  headless runs over several binaries do not overwrite each other. */
    protected String defaultOut(String stem) {
        String prog = currentProgram.getName();
        int dot = prog.lastIndexOf('.');
        if (dot > 0) prog = prog.substring(0, dot);
        prog = prog.replace(' ', '_');
        return prog + "_" + stem + ".json";
    }
}
