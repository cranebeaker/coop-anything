import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * Dump the vtable that contains a given function pointer.
 *
 * The M0 experiment needs to know which vtable slot of the script manager
 * loads a script and how the script type is classified.
 *
 * Usage:
 *   DumpVTable.java <func-hex> <lo-offset> <hi-offset>
 */
public class DumpVTable extends GhidraScript {

    private static long hex(String s) {
        String t = s.startsWith("0x") || s.startsWith("0X") ? s.substring(2) : s;
        return Long.parseLong(t, 16);
    }

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            println("usage: DumpVTable.java <func-hex> [lo] [hi]");
            return;
        }
        long target = hex(args[1]);
        long lo = args.length > 2 ? hex(args[2]) : 0x100;
        long hi = args.length > 3 ? hex(args[3]) : 0x200;

        Memory mem = currentProgram.getMemory();
        byte[] needle = new byte[8];
        ByteBuffer bb = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN);
        bb.putLong(target);
        System.arraycopy(bb.array(), 0, needle, 0, 8);

        Address search = mem.getMinAddress();
        Address hit = mem.findBytes(search, needle, null, true, monitor);
        while (hit != null) {
            println("vtable entry for 0x" + Long.toHexString(target) + " at " + hit);
            long base = hit.getOffset() - lo;
            Address baseAddr = hit.subtract(lo);
            println("  base guess: " + baseAddr);
            for (long off = 0; off <= (hi - lo); off += 8) {
                Address a = baseAddr.add(off);
                try {
                    long v = mem.getLong(a);
                    println(String.format("  +0x%03x -> 0x%x", off, v));
                } catch (Exception e) {
                    println(String.format("  +0x%03x -> <unreadable>", off));
                }
            }
            search = hit.add(1);
            hit = mem.findBytes(search, needle, null, true, monitor);
        }
        println("done");
    }
}
