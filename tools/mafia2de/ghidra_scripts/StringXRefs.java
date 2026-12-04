import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionManager;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceManager;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * Find cross-references to key strings for mission system, Lua VM, EOS, save paths.
 *
 * Ghidra 12.1.4 API notes:
 *   - MemoryBlock.isReadable() does not exist, it is isRead()
 */
public class StringXRefs extends GhidraScript {

    private PrintWriter out;
    private List<StringXRef> results = new ArrayList<>();

    public static class StringXRef {
        String stringValue;
        Address stringAddress;
        List<XRefInfo> xrefs = new ArrayList<>();
    }

    public static class XRefInfo {
        Address fromAddress;
        String functionName;
        String referenceType;
    }

    // Keywords to search for
    private static final String[] KEYWORDS = {
        // Lua
        "hks", "HavokScript", "luaL_Reg", "lua_State", "lua_CFunction",
        "lua_push", "lua_get", "lua_set", "lua_call", "lua_pcall",
        "Lua 5.1", "bad header", "package.path", "LUA_PATH",

        // Mission/Story
        "mm_", "cp_", "SetMissionState", "QuestSetCustomState",
        "ObjectiveActivate", "RequestCheckpointSave", "ShowMissionRestart",
        "SetCurrentStoryId", "GameOver", "CityTransfer",
        "AddQuestChapter", "AddQuestObjective", "UpdateSimpleObjective",
        "RegisterVehicleDirect", "CreateScriptActorAction",
        "ModifyGameTime", "ShowTitleCard", "title_card",
        "GetActivePlayer", "SetActivePlayer",

        // Save system
        "SHGetFolderPathA", "CSIDL_PERSONAL", "My Games",
        "Mafia II Definitive Edition", "Mafia Definitive Edition",
        "Saves", "profiles", "gamesaves", ".sav", ".pf",

        // Steam / EOS
        "EOS_", "eossdk", "EOS_Platform", "EOS_Auth", "EOS_P2P",
        "EOS_Connect", "EOS_Lobby", "EOS_Sessions",
        "SteamNetworking005", "SteamNetworkingSockets", "steam_api64",
        "CreateP2PSession", "SendP2PPacket", "AcceptP2PPacket",

        // Engine/Managers
        "C_GameDirector", "C_QuestManager", "C_MissionManager",
        "C_TrafficSystem", "C_PoliceForce", "C_AISystem",
        "C_SaveManager", "C_StreamingWorld", "C_ScriptWrapper",
        "C_ScriptMachineWrapper", "C_SDSScriptMachineManager",

        // SDS/Archives and script loading
        "SDS", ".vi.compiled", ".ires.compiled", ".entity.compiled",
        "sds_retail", "script/", "scripts/", "missions/",
        "/scripts/missions/", "import.lua", "sdsconfig",
        "UprezzedWithRes", "gameparams", "StreamMapa", "FrameProps"
    };

    @Override
    protected void run() throws Exception {
        String outputPath = getScriptArgs().length > 0 ? getScriptArgs()[0] : defaultOut("string_xrefs");
        out = new PrintWriter(new FileWriter(outputPath));

        println("Searching for key strings and their xrefs...");
        searchStrings();

        println("Found " + results.size() + " strings with xrefs");
        writeJSON();
        out.close();
        println("Results written to " + outputPath);
    }

    private void searchStrings() throws Exception {
        Memory mem = currentProgram.getMemory();
        ReferenceManager refMan = currentProgram.getReferenceManager();
        Set<String> foundStrings = new HashSet<>();

        for (MemoryBlock block : mem.getBlocks()) {
            if (!block.isRead() || !block.isInitialized()) continue;

            long size = block.getSize();
            if (size <= 0) continue;
            if (size > 512L * 1024 * 1024) continue;

            byte[] buf = new byte[(int) size];
            int got;
            try {
                got = mem.getBytes(block.getStart(), buf);
            } catch (Exception e) {
                continue;
            }
            if (got <= 0) continue;

            Address base = block.getStart();
            int n = got;

            // Walk the block once and test the start of every ASCII run.
            int i = 0;
            while (i < n) {
                monitor.checkCancelled();
                byte b = buf[i];
                if (b >= 32 && b <= 126) {
                    int j = i;
                    while (j < n && buf[j] >= 32 && buf[j] <= 126) j++;
                    if (j - i >= 3) {
                        String str = new String(buf, i, j - i, "US-ASCII");
                        boolean matched = false;
                        for (String kw : KEYWORDS) {
                            if (str.contains(kw)) {
                                matched = true;
                                break;
                            }
                        }
                        if (matched && foundStrings.add(str + "@" + (base.add(i)))) {
                            processString(str, base.add(i), refMan);
                        }
                    }
                    i = j + 1;
                } else {
                    i++;
                }
            }
        }
    }

    private void processString(String str, Address strAddr, ReferenceManager refMan) {
        StringXRef entry = new StringXRef();
        entry.stringValue = str;
        entry.stringAddress = strAddr;

        var refs = refMan.getReferencesTo(strAddr);
        while (refs.hasNext()) {
            Reference ref = refs.next();
            Address fromAddr = ref.getFromAddress();
            Function func = getFunctionContaining(fromAddr);

            XRefInfo xref = new XRefInfo();
            xref.fromAddress = fromAddr;
            xref.functionName = func != null ? func.getName() : ("unknown_" + fromAddr);
            xref.referenceType = ref.getReferenceType().toString();
            entry.xrefs.add(xref);
        }

        // Also get the function that contains this string in its body
        FunctionManager fm = currentProgram.getFunctionManager();
        Function func = fm.getFunctionContaining(strAddr);
        if (func != null) {
            XRefInfo xref = new XRefInfo();
            xref.fromAddress = func.getEntryPoint();
            xref.functionName = func.getName();
            xref.referenceType = "CONTAINED_IN";
            entry.xrefs.add(xref);
        }

        if (!entry.xrefs.isEmpty()) {
            results.add(entry);
        }
    }

    private void writeJSON() {
        out.println("{");
        out.println("  \"strings\": [");
        for (int i = 0; i < results.size(); i++) {
            StringXRef s = results.get(i);
            out.println("    {");
            out.println("      \"value\": \"" + escapeJSON(s.stringValue) + "\",");
            out.println("      \"address\": \"" + s.stringAddress + "\",");
            out.println("      \"xref_count\": " + s.xrefs.size() + ",");
            out.println("      \"xrefs\": [");
            for (int j = 0; j < s.xrefs.size(); j++) {
                XRefInfo x = s.xrefs.get(j);
                out.println("        { \"from\": \"" + x.fromAddress + "\", \"function\": \""
                        + escapeJSON(x.functionName) + "\", \"type\": \"" + escapeJSON(x.referenceType) + "\" }"
                        + (j < s.xrefs.size() - 1 ? "," : ""));
            }
            out.println("      ]");
            out.println("    }" + (i < results.size() - 1 ? "," : ""));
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
