import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSetView;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.LinkedHashSet;
import java.util.Set;

/**
 * Find the code that refers to a string and decompile it.
 *
 * The M0 experiment needs to know how the engine runs a Lua script: which
 * function loads a chunk, whether the top level of the chunk is executed
 * when the chunk is loaded, and what happens when the chunk raises an
 * error. The strings "onCreate", "onGameInit" and "onTick" are the names
 * the engine looks up in the environment of a script, so the functions that
 * refer to them are the script manager.
 *
 * Usage:
 *   FindStringXRefFuncs.java <out-dir> <string> [<string> ...]
 *
 * For every string the script looks the bytes up in the memory of the
 * program, collects the references to every occurrence and decompiles the
 * function that contains each reference. The result is written to
 * <out-dir>/xref_<program>_<string>_<address>.c
 *
 * Ghidra 12.1.4 API notes:
 *   - Memory.findBytes(Address, byte[], byte[], boolean, TaskMonitor)
 *   - ReferenceManager.getReferencesTo(Address) returns a ReferenceIterator
 */
public class FindStringXRefFuncs extends GhidraScript {

    private DecompInterface decomp;

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) {
            println("usage: FindStringXRefFuncs.java <out-dir> <string> [<string> ...]");
            return;
        }
        String outDir = args[0];
        Files.createDirectories(Paths.get(outDir));

        decomp = new DecompInterface();
        if (!decomp.openProgram(currentProgram)) {
            println("decompiler failed to open program: " + decomp.getLastMessage());
            return;
        }
        decomp.setSimplificationStyle("decompile");

        String prog = currentProgram.getName();
        int dot = prog.lastIndexOf('.');
        if (dot > 0) prog = prog.substring(0, dot);
        prog = prog.replace(' ', '_');

        Memory mem = currentProgram.getMemory();
        int totalFuncs = 0;

        for (int a = 1; a < args.length; a++) {
            String needle = args[a];
            byte[] bytes = needle.getBytes("US-ASCII");
            Address search = mem.getMinAddress();
            Address hit = mem.findBytes(search, bytes, null, true, monitor);
            if (hit == null) {
                println("string not found: " + needle);
                continue;
            }
            println("string '" + needle + "' found at " + hit);

            Set<Address> funcAddrs = new LinkedHashSet<>();
            while (hit != null) {
                ReferenceIterator it = currentProgram.getReferenceManager()
                        .getReferencesTo(hit);
                while (it.hasNext()) {
                    Reference ref = it.next();
                    Function f = getFunctionContaining(ref.getFromAddress());
                    if (f == null) {
                        f = getFunctionAt(ref.getFromAddress());
                    }
                    if (f == null) {
                        println("  ref at " + ref.getFromAddress()
                                + " is not inside a function");
                        continue;
                    }
                    funcAddrs.add(f.getEntryPoint());
                    println("  ref at " + ref.getFromAddress() + " in " + f.getName());
                }
                search = hit.add(1);
                hit = mem.findBytes(search, bytes, null, true, monitor);
            }

            for (Address fa : funcAddrs) {
                Function f = getFunctionAt(fa);
                if (f == null) continue;
                DecompileResults res = decomp.decompileFunction(f, 90, monitor);
                if (!res.decompileCompleted() || res.getDecompiledFunction() == null) {
                    println("  decompile failed for " + f.getName() + ": "
                            + (res.getErrorMessage() != null ? res.getErrorMessage() : "?"));
                    continue;
                }
                String name = "xref_" + prog + "_" + needle + "_"
                        + fa.toString().replace(":", "_") + ".c";
                try (PrintWriter out = new PrintWriter(new FileWriter(
                        Paths.get(outDir, name).toString()))) {
                    out.println("/* " + f.getName() + " @ " + f.getEntryPoint()
                            + " referred to '" + needle + "' */");
                    out.println(res.getDecompiledFunction().getC());
                }
                totalFuncs++;
                println("  wrote " + name);
            }
        }

        decomp.dispose();
        println("done, " + totalFuncs + " function(s) written to " + outDir);
    }
}
