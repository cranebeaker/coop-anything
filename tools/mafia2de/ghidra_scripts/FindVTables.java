import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionManager;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolTable;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.List;

/**
 * Find and analyze vtables for key game classes:
 * C_GameDirector, C_QuestManager, C_MissionManager, C_TrafficSystem, etc.
 *
 * Ghidra 12.1.4 API notes:
 *   - MemoryBlock.isReadable() does not exist, it is isRead()
 *   - SymbolTable.getSymbols(Address, Address) does not exist; the range
 *     variant is getSymbols(AddressSetView, SymbolType, boolean)
 */
public class FindVTables extends GhidraScript {

    private PrintWriter out;
    private List<VTableInfo> vtables = new ArrayList<>();

    public static class VTableInfo {
        Address address;
        String className;
        int methodCount;
        List<MethodInfo> methods = new ArrayList<>();
    }

    public static class MethodInfo {
        int index;
        Address funcAddr;
        String funcName;
    }

    // Known class name patterns
    private static final String[] CLASS_PATTERNS = {
        "C_GameDirector", "C_Quest", "C_Mission", "C_Plotlines",
        "C_DialogState", "C_Journal", "C_Streaming", "C_Police",
        "C_Traffic", "C_AI", "C_Save", "C_GameActivities",
        "C_ScriptWrapper", "C_ScriptMachine", "C_SDS",
        "GameDirector", "QuestManager", "MissionManager", "ScriptWrapper"
    };

    @Override
    protected void run() throws Exception {
        String outputPath = getScriptArgs().length > 0 ? getScriptArgs()[0] : defaultOut("vtables");
        out = new PrintWriter(new FileWriter(outputPath));

        println("Scanning for vtables...");
        scanForVTables();
        identifyClasses();

        println("Found " + vtables.size() + " vtables");
        writeJSON();
        out.close();
        println("Results written to " + outputPath);
    }

    private void scanForVTables() throws Exception {
        Memory mem = currentProgram.getMemory();

        for (MemoryBlock block : mem.getBlocks()) {
            if (!block.isRead() || !block.isInitialized()) continue;
            if (block.isExecute()) continue; // .rdata, .data

            long size = block.getSize();
            if (size <= 0) continue;
            Address start = block.getStart();
            Address end = start.add(size - 8);

            Address addr = start;
            while (addr.compareTo(end) <= 0) {
                monitor.checkCancelled();

                long firstPtr = readPointer(addr);
                if (firstPtr == 0) {
                    addr = addr.add(8);
                    continue;
                }

                Address firstTarget = toAddr(firstPtr);
                if (!mem.contains(firstTarget)) {
                    addr = addr.add(8);
                    continue;
                }

                MemoryBlock targetBlock = mem.getBlock(firstTarget);
                if (targetBlock == null || !targetBlock.isExecute()) {
                    addr = addr.add(8);
                    continue;
                }

                // Count consecutive function pointers
                int count = 0;
                Address check = addr;
                List<Address> methodAddrs = new ArrayList<>();

                while (count < 100) {
                    long ptrVal = readPointer(check);
                    if (ptrVal == 0) break;
                    Address ptr = toAddr(ptrVal);
                    if (!mem.contains(ptr)) break;
                    MemoryBlock mb = mem.getBlock(ptr);
                    if (mb == null || !mb.isExecute()) break;
                    methodAddrs.add(ptr);
                    count++;
                    check = check.add(8);
                }

                if (count >= 3) {
                    VTableInfo vt = new VTableInfo();
                    vt.address = addr;
                    vt.methodCount = count;

                    FunctionManager fm = currentProgram.getFunctionManager();
                    for (int i = 0; i < methodAddrs.size(); i++) {
                        Function func = fm.getFunctionAt(methodAddrs.get(i));
                        MethodInfo mi = new MethodInfo();
                        mi.index = i;
                        mi.funcAddr = methodAddrs.get(i);
                        mi.funcName = func != null ? func.getName() : ("sub_" + methodAddrs.get(i));
                        vt.methods.add(mi);
                    }

                    vtables.add(vt);
                    addr = check; // Skip past this vtable
                } else {
                    addr = addr.add(8);
                }
            }
        }
    }

    private void identifyClasses() {
        SymbolTable symTab = currentProgram.getSymbolTable();

        for (VTableInfo vt : vtables) {
            Symbol sym = symTab.getPrimarySymbol(vt.address);
            if (sym != null) {
                vt.className = sym.getName();
                continue;
            }

            // Look for a class name in the method names
            if (vt.methods.size() > 0) {
                for (MethodInfo mi : vt.methods) {
                    for (String pattern : CLASS_PATTERNS) {
                        if (mi.funcName.contains(pattern)) {
                            vt.className = pattern + "_vtable";
                            break;
                        }
                    }
                    if (vt.className != null) break;
                }
            }

            // Check the symbol at the vtable address itself
            if (vt.className == null) {
                Symbol[] syms = symTab.getSymbols(vt.address);
                for (Symbol s : syms) {
                    String name = s.getName();
                    for (String pattern : CLASS_PATTERNS) {
                        if (name.contains(pattern)) {
                            vt.className = pattern + "_vtable";
                            break;
                        }
                    }
                    if (vt.className != null) break;
                }
            }

            if (vt.className == null) {
                vt.className = "unknown_vtable_" + vt.address;
            }
        }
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

    private void writeJSON() {
        out.println("{");
        out.println("  \"vtables\": [");
        for (int i = 0; i < vtables.size(); i++) {
            VTableInfo vt = vtables.get(i);
            out.println("    {");
            out.println("      \"address\": \"" + vt.address + "\",");
            out.println("      \"class_name\": \"" + escapeJSON(vt.className) + "\",");
            out.println("      \"method_count\": " + vt.methodCount + ",");
            out.println("      \"methods\": [");
            for (int j = 0; j < vt.methods.size(); j++) {
                MethodInfo mi = vt.methods.get(j);
                out.println("        { \"index\": " + mi.index + ", \"address\": \"" + mi.funcAddr
                        + "\", \"name\": \"" + escapeJSON(mi.funcName) + "\" }"
                        + (j < vt.methods.size() - 1 ? "," : ""));
            }
            out.println("      ]");
            out.println("    }" + (i < vtables.size() - 1 ? "," : ""));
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
