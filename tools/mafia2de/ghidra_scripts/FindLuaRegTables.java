import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolTable;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Find all luaL_Reg tables in the binary.
 * luaL_Reg structure: { const char *name; lua_CFunction func; }
 * In 64-bit: 16 bytes per entry (8 bytes name pointer + 8 bytes function pointer)
 * Terminated by { NULL, NULL }
 *
 * The scan only walks non-executable, initialized data blocks (.rdata, .data),
 * stepping 8 bytes at a time and looking for the 16 byte entry pattern.
 *
 * Ghidra 12.1.4 API notes:
 *   - MemoryBlock.isReadable() does not exist, it is isRead()
 *   - MemoryBlock.isExecuteOnly() does not exist, use !isExecute()
 *   - Memory.getBytes(Address, byte[]) returns the number of bytes read
 */
public class FindLuaRegTables extends GhidraScript {

    private PrintWriter out;
    private List<LuaRegTable> tables = new ArrayList<>();

    public static class LuaRegTable {
        Address tableAddr;
        Address endAddr; // address just past the {NULL,NULL} terminator
        String name; // inferred from nearby symbol or string
        List<LuaRegEntry> entries = new ArrayList<>();
    }

    public static class LuaRegEntry {
        String name;
        Address funcAddr;
    }

    @Override
    protected void run() throws Exception {
        String outputPath = getScriptArgs().length > 0 ? getScriptArgs()[0] : defaultOut("lua_reg_tables");
        out = new PrintWriter(new FileWriter(outputPath));

        println("Scanning for luaL_Reg tables...");
        scanForLuaRegTables();

        println("Found " + tables.size() + " potential luaL_Reg tables");
        writeJSON();
        out.close();
        println("Results written to " + outputPath);
    }

    private void scanForLuaRegTables() throws Exception {
        Memory mem = currentProgram.getMemory();

        for (MemoryBlock block : mem.getBlocks()) {
            if (!block.isRead() || !block.isInitialized()) continue;
            if (block.isExecute()) continue; // tables live in .rdata/.data

            long size = block.getSize();
            if (size <= 0) continue;

            Address start = block.getStart();
            Address end = start.add(size - 16);

            Address addr = start;
            while (addr.compareTo(end) <= 0) {
                monitor.checkCancelled();

                long namePtrVal = readPointer(addr);
                if (namePtrVal == 0) {
                    addr = addr.add(8);
                    continue;
                }

                Address namePtr = toAddr(namePtrVal);
                if (!mem.contains(namePtr)) {
                    addr = addr.add(8);
                    continue;
                }

                long funcPtrVal = readPointer(addr.add(8));
                if (funcPtrVal == 0) {
                    addr = addr.add(8);
                    continue;
                }

                Address funcPtr = toAddr(funcPtrVal);
                if (!mem.contains(funcPtr)) {
                    addr = addr.add(8);
                    continue;
                }

                String funcName = readString(namePtr, 64);
                if (funcName == null || funcName.length() < 2) {
                    addr = addr.add(8);
                    continue;
                }

                MemoryBlock funcBlock = mem.getBlock(funcPtr);
                if (funcBlock == null || !funcBlock.isExecute()) {
                    addr = addr.add(8);
                    continue;
                }

                // Found a potential entry, now scan forward for the table.
                LuaRegTable table = scanTableFromEntry(addr, funcName, funcPtr);
                if (table != null && table.entries.size() >= 2) {
                    tables.add(table);
                    addr = table.endAddr;
                } else {
                    addr = addr.add(8);
                }
            }
        }

        deduplicateTables();
    }

    private LuaRegTable scanTableFromEntry(Address firstEntryAddr, String firstName, Address firstFunc)
            throws Exception {
        LuaRegTable table = new LuaRegTable();
        table.tableAddr = firstEntryAddr;
        LuaRegEntry first = new LuaRegEntry();
        first.name = firstName;
        first.funcAddr = firstFunc;
        table.entries.add(first);

        Address curr = firstEntryAddr.add(16);
        Memory mem = currentProgram.getMemory();

        while (true) {
            monitor.checkCancelled();

            long namePtrVal = readPointer(curr);
            long funcPtrVal = readPointer(curr.add(8));

            // Terminator: both NULL
            if (namePtrVal == 0 && funcPtrVal == 0) {
                break;
            }

            if (namePtrVal == 0 || funcPtrVal == 0) {
                return null; // Invalid entry
            }

            Address namePtr = toAddr(namePtrVal);
            Address funcPtr = toAddr(funcPtrVal);

            if (!mem.contains(namePtr) || !mem.contains(funcPtr)) {
                return null;
            }

            String funcName = readString(namePtr, 64);
            if (funcName == null || funcName.length() < 2) {
                return null;
            }

            MemoryBlock funcBlock = mem.getBlock(funcPtr);
            if (funcBlock == null || !funcBlock.isExecute()) {
                return null;
            }

            LuaRegEntry e = new LuaRegEntry();
            e.name = funcName;
            e.funcAddr = funcPtr;
            table.entries.add(e);
            curr = curr.add(16);

            if (table.entries.size() > 500) break;
        }

        // curr now points just past the {NULL,NULL} terminator
        table.endAddr = curr;
        table.name = getTableName(table.tableAddr);

        return table;
    }

    private String getTableName(Address tableAddr) {
        SymbolTable symTab = currentProgram.getSymbolTable();
        Symbol sym = symTab.getPrimarySymbol(tableAddr);
        if (sym != null) return sym.getName();

        // Look for a string reference nearby
        Memory mem = currentProgram.getMemory();
        for (int i = -32; i <= 32; i += 8) {
            Address check = tableAddr.add(i);
            long val = readPointer(check);
            if (val != 0) {
                String s = readString(toAddr(val), 64);
                if (s != null && (s.contains("lua") || s.contains("Lua") || s.contains("reg") || s.contains("Reg"))) {
                    return s;
                }
            }
        }
        return "luaL_Reg@" + tableAddr.toString();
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

    private void deduplicateTables() {
        Map<Address, LuaRegTable> unique = new LinkedHashMap<>();
        for (LuaRegTable t : tables) {
            LuaRegTable existing = unique.get(t.tableAddr);
            if (existing == null || t.entries.size() > existing.entries.size()) {
                unique.put(t.tableAddr, t);
            }
        }
        tables.clear();
        tables.addAll(unique.values());
    }

    private void writeJSON() {
        out.println("{");
        out.println("  \"tables\": [");
        for (int i = 0; i < tables.size(); i++) {
            LuaRegTable t = tables.get(i);
            out.println("    {");
            out.println("      \"address\": \"" + t.tableAddr + "\",");
            out.println("      \"name\": \"" + escapeJSON(t.name) + "\",");
            out.println("      \"entry_count\": " + t.entries.size() + ",");
            out.println("      \"entries\": [");
            for (int j = 0; j < t.entries.size(); j++) {
                LuaRegEntry e = t.entries.get(j);
                out.println("        { \"name\": \"" + escapeJSON(e.name) + "\", \"address\": \"" + e.funcAddr + "\" }"
                        + (j < t.entries.size() - 1 ? "," : ""));
            }
            out.println("      ]");
            out.println("    }" + (i < tables.size() - 1 ? "," : ""));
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
