package java.nio.channels.spi;

import java.io.IOException;
import java.nio.channels.ClosedChannelException;
import java.nio.channels.ClosedSelectorException;
import java.nio.channels.SelectableChannel;
import java.nio.channels.SelectionKey;
import java.nio.channels.Selector;
import java.util.ArrayList;

public abstract class AbstractSelectableChannel extends SelectableChannel {
    private final SelectorProvider provider;
    private final ArrayList<SelectionKey> keys = new ArrayList<SelectionKey>();
    private final Object keyLock = new Object();
    private final Object regLock = new Object();
    private volatile boolean blocking = true;

    protected AbstractSelectableChannel(SelectorProvider provider) {
        this.provider = provider;
    }

    @Override
    public final SelectorProvider provider() {
        return provider;
    }

    private SelectionKey findKey(Selector sel) {
        synchronized (keyLock) {
            for (int i = 0; i < keys.size(); i++) {
                SelectionKey k = keys.get(i);
                if (k != null && k.selector() == sel) return k;
            }
            return null;
        }
    }

    void removeKey(SelectionKey k) {
        synchronized (keyLock) {
            keys.remove(k);
            if (k instanceof AbstractSelectionKey) {
                ((AbstractSelectionKey) k).invalidate();
            }
        }
    }

    @Override
    public final boolean isRegistered() {
        synchronized (keyLock) {
            return !keys.isEmpty();
        }
    }

    @Override
    public final SelectionKey keyFor(Selector sel) {
        return findKey(sel);
    }

    @Override
    public final SelectionKey register(Selector sel, int ops, Object att) throws ClosedChannelException {
        if (sel == null) throw new NullPointerException("sel");
        if ((ops & ~validOps()) != 0) throw new IllegalArgumentException("Invalid ops: " + ops);
        if (!isOpen()) throw new ClosedChannelException();
        if (!sel.isOpen()) throw new ClosedSelectorException();
        synchronized (regLock) {
            if (!isOpen()) throw new ClosedChannelException();
            synchronized (keyLock) {
                SelectionKey k = findKey(sel);
                if (k != null) {
                    k.interestOps(ops);
                    k.attach(att);
                } else {
                    k = ((AbstractSelector) sel).register(this, ops, att);
                    keys.add(k);
                }
                return k;
            }
        }
    }

    @Override
    protected final void implCloseChannel() throws IOException {
        implCloseSelectableChannel();
        SelectionKey[] snapshot;
        synchronized (keyLock) {
            snapshot = keys.toArray(new SelectionKey[keys.size()]);
        }
        for (int i = 0; i < snapshot.length; i++) {
            if (snapshot[i] != null) snapshot[i].cancel();
        }
    }

    protected abstract void implCloseSelectableChannel() throws IOException;

    @Override
    public final boolean isBlocking() {
        synchronized (regLock) {
            return blocking;
        }
    }

    @Override
    public final Object blockingLock() {
        return regLock;
    }

    @Override
    public final SelectableChannel configureBlocking(boolean block) throws IOException {
        synchronized (regLock) {
            if (!isOpen()) throw new ClosedChannelException();
            if (blocking == block) return this;
            implConfigureBlocking(block);
            blocking = block;
        }
        return this;
    }

    protected abstract void implConfigureBlocking(boolean block) throws IOException;
}
