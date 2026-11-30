import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.List;

/**
 * Dump every printable ASCII and UTF-16 string in the program together with
 * its address and the function that references it.
 *
 * For a shipped retail binary the symbol table is stripped, so the string
 * table is the main source of ground truth: the Lua C API names, the
 * SDS/resource type names, the save paths and the EOS entry points all
 * show up here.
 *
 * Output is JSON Lines (one object per line) so that a 35 MB binary does not
 * need one giant JSON array in memory.
 *
 * Ghidra 12.1.4 API notes:
 *   - MemoryBlock.isReadable() does not exist, it is isRead()
 *   - Memory.getBytes(Address, byte[]) returns the number of bytes read;
 *     there is no getBytes(Address, int length) overload
 */
public class DumpStrings extends GhidraScript {

    private static class Hit {
        String text;
        Address addr;
        boolean utf16;
        String refFunc;
    }

    @Override
    protected void run() throws Exception {
        String outputPath = getScriptArgs().length > 0 ? getScriptArgs()[0] : defaultOut("strings");
        PrintWriter out = new PrintWriter(new FileWriter(outputPath));

        Memory mem = currentProgram.getMemory();
        List<Hit> hits = new ArrayList<>();

        for (MemoryBlock block : mem.getBlocks()) {
            if (!block.isRead() || !block.isInitialized()) continue;

            long size = block.getSize();
            if (size <= 0) continue;
            if (size > 512L * 1024 * 1024) continue; // sanity, no binary has this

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

            // ASCII runs
            int i = 0;
            while (i < n) {
                monitor.checkCancelled();
                byte b = buf[i];
                if (b >= 32 && b <= 126) {
                    int j = i;
                    while (j < n && buf[j] >= 32 && buf[j] <= 126) j++;
                    if (j - i >= 4) {
                        Hit h = new Hit();
                        h.text = new String(buf, i, j - i, "US-ASCII");
                        h.addr = base.add(i);
                        h.utf16 = false;
                        hits.add(h);
                    }
                    i = j + 1;
                } else {
                    i++;
                }
            }

            // UTF-16LE runs
            i = 0;
            while (i + 1 < n) {
                monitor.checkCancelled();
                int c = (buf[i] & 0xff) | ((buf[i + 1] & 0xff) << 8);
                if (c >= 32 && c <= 126) {
                    int j = i;
                    StringBuilder sb = new StringBuilder();
                    while (j + 1 < n) {
                        int cc = (buf[j] & 0xff) | ((buf[j + 1] & 0xff) << 8);
                        if (cc < 32 || cc > 126) break;
                        sb.append((char) cc);
                        j += 2;
                    }
                    if (sb.length() >= 4) {
                        Hit h = new Hit();
                        h.text = sb.toString();
                        h.addr = base.add(i);
                        h.utf16 = true;
                        hits.add(h);
                    }
                    i = j + 2;
                } else {
                    i += 2;
                }
            }
        }

        // Resolve the referencing function for each string.
        for (Hit h : hits) {
            h.refFunc = "";
            try {
                var refs = currentProgram.getReferenceManager().getReferencesTo(h.addr);
                while (refs.hasNext()) {
                    var ref = refs.next();
                    Function f = getFunctionContaining(ref.getFromAddress());
                    if (f != null) {
                        h.refFunc = f.getEntryPoint().toString();
                        break;
                    }
                }
            } catch (Exception e) {
                // ignore
            }
        }

        for (Hit h : hits) {
            out.println("{ \"address\": \"" + h.addr + "\", \"utf16\": " + h.utf16
                    + ", \"ref_func\": \"" + escapeJSON(h.refFunc) + "\", \"text\": \""
                    + escapeJSON(h.text) + "\" }");
        }
        out.close();
        println("Wrote " + hits.size() + " strings to " + outputPath);
    }

    /** Default output file name, prefixed with the program name so that
     *  headless runs over several binaries do not overwrite each other. */
    protected String defaultOut(String stem) {
        String prog = currentProgram.getName();
        int dot = prog.lastIndexOf('.');
        if (dot > 0) prog = prog.substring(0, dot);
        prog = prog.replace(' ', '_');
        return prog + "_" + stem + ".jsonl";
    }

    private String escapeJSON(String s) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '\\' || c == '"') sb.append('\\').append(c);
            else if (c == '\n') sb.append("\\n");
            else if (c == '\r') sb.append("\\r");
            else if (c == '\t') sb.append("\\t");
            else if (c < 32 || c > 126) sb.append(String.format("\\u%04x", (int) c));
            else sb.append(c);
        }
        return sb.toString();
    }
}
