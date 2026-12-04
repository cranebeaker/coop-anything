import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.LinkedHashSet;
import java.util.Set;

/**
 * Decompile every function that calls a given function.
 *
 * The M0 experiment needs to know who loads and runs a Lua chunk. The
 * undump function (FUN_1405dc6b0) only parses a binary chunk into a
 * Proto; the caller that turns the Proto into a running closure is the
 * one that matters.
 *
 * Usage:
 *   FindFuncXRefFuncs.java <out-dir> <addr> [<addr> ...]
 *
 * The addresses are plain Ghidra addresses (1405dc6b0). For each one the
 * script collects the callers and writes
 * <out-dir>/xref_<program>_<addr>_<caller>.c
 */
public class FindFuncXRefFuncs extends GhidraScript {

    private DecompInterface decomp;

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) {
            println("usage: FindFuncXRefFuncs.java <out-dir> <addr> [<addr> ...]");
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

        for (int a = 1; a < args.length; a++) {
            Address target = toAddr(args[a]);
            println("callers of " + target);
            Set<Address> funcAddrs = new LinkedHashSet<>();
            ReferenceIterator it = currentProgram.getReferenceManager()
                    .getReferencesTo(target);
            while (it.hasNext()) {
                Reference ref = it.next();
                Function f = getFunctionContaining(ref.getFromAddress());
                if (f == null) {
                    println("  ref at " + ref.getFromAddress()
                            + " is not inside a function");
                    continue;
                }
                funcAddrs.add(f.getEntryPoint());
                println("  called from " + f.getName() + " @ " + f.getEntryPoint());
            }
            for (Address fa : funcAddrs) {
                Function f = getFunctionAt(fa);
                if (f == null) continue;
                DecompileResults res = decomp.decompileFunction(f, 90, monitor);
                if (!res.decompileCompleted() || res.getDecompiledFunction() == null) {
                    println("  decompile failed for " + f.getName());
                    continue;
                }
                String name = "xref_" + prog + "_" + args[a] + "_"
                        + fa.toString().replace(":", "_") + ".c";
                try (PrintWriter out = new PrintWriter(new FileWriter(
                        Paths.get(outDir, name).toString()))) {
                    out.println("/* " + f.getName() + " @ " + f.getEntryPoint()
                            + " calls " + args[a] + " */");
                    out.println(res.getDecompiledFunction().getC());
                }
                println("  wrote " + name);
            }
        }

        decomp.dispose();
        println("done");
    }
}
