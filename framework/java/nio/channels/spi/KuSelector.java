package java.nio.channels.spi;

import java.io.IOException;
import java.nio.channels.CancelledKeyException;
import java.nio.channels.ClosedSelectorException;
import java.nio.channels.SelectableChannel;
import java.nio.channels.SelectionKey;
import java.nio.channels.Selector;
import java.util.Collections;
import java.util.LinkedHashSet;
import java.util.Set;
import libcore.io.KuNet;

final class KuSelector extends AbstractSelector {
    private final Set<SelectionKey> mKeys = new LinkedHashSet<SelectionKey>();
    private final Set<SelectionKey> mSelectedKeys = new LinkedHashSet<SelectionKey>();
    private final Set<SelectionKey> mPublicKeys = Collections.unmodifiableSet(mKeys);
    private final Object mWakeupLock = new Object();
    private boolean mWokenUp;

    KuSelector(SelectorProvider provider) {
        super(provider);
    }

    @Override
    public Set<SelectionKey> keys() {
        if (!isOpen()) throw new ClosedSelectorException();
        return mPublicKeys;
    }

    @Override
    public Set<SelectionKey> selectedKeys() {
        if (!isOpen()) throw new ClosedSelectorException();
        return mSelectedKeys;
    }

    @Override
    public int selectNow() throws IOException {
        return doSelect(-1L);
    }

    @Override
    public int select(long timeout) throws IOException {
        if (timeout < 0L) throw new IllegalArgumentException("Negative timeout");
        return doSelect(timeout);
    }

    @Override
    public int select() throws IOException {
        return doSelect(0L);
    }

    private int doSelect(long timeout) throws IOException {
        if (!isOpen()) throw new ClosedSelectorException();
        long deadline = timeout > 0L ? (System.nanoTime() + timeout * 1000000L) : 0L;
        while (true) {
            if (!isOpen()) throw new ClosedSelectorException();
            processCancelledKeys();
            int updated = pollKeys();
            if (updated > 0 || timeout < 0L) {
                synchronized (mWakeupLock) {
                    mWokenUp = false;
                }
                return updated;
            }
            boolean hasPollable;
            synchronized (mKeys) {
                hasPollable = hasActiveReadOrAcceptKeys();
            }
            long waitMs;
            if (timeout == 0L) {
                waitMs = hasPollable ? 10L : 0L;
            } else {
                long remNs = deadline - System.nanoTime();
                if (remNs <= 0L) {
                    synchronized (mWakeupLock) {
                        mWokenUp = false;
                    }
                    return 0;
                }
                long remMs = (remNs + 999999L) / 1000000L;
                waitMs = hasPollable ? Math.min(remMs, 10L) : remMs;
            }
            synchronized (mWakeupLock) {
                if (mWokenUp || !isOpen()) {
                    mWokenUp = false;
                    processCancelledKeys();
                    return pollKeys();
                }
                try {
                    if (waitMs == 0L) mWakeupLock.wait();
                    else mWakeupLock.wait(waitMs);
                } catch (InterruptedException e) {
                    Thread.currentThread().interrupt();
                    mWokenUp = false;
                    return 0;
                }
                if (mWokenUp) {
                    mWokenUp = false;
                    processCancelledKeys();
                    return pollKeys();
                }
            }
        }
    }

    private boolean hasActiveReadOrAcceptKeys() {
        for (SelectionKey key : mKeys) {
            if (!key.isValid()) continue;
            int ops = ((KuSelectionKey) key).interestOpsNoCheck();
            if ((ops & (SelectionKey.OP_READ | SelectionKey.OP_ACCEPT)) != 0) {
                return true;
            }
        }
        return false;
    }

    private int pollKeys() {
        SelectionKey[] snapshot;
        synchronized (mKeys) {
            snapshot = mKeys.toArray(new SelectionKey[mKeys.size()]);
        }
        int newlyReady = 0;
        for (int i = 0; i < snapshot.length; i++) {
            KuSelectionKey k = (KuSelectionKey) snapshot[i];
            if (!k.isValid()) continue;
            int interest = k.interestOpsNoCheck();
            if (interest == 0) continue;
            int ready = 0;
            SelectableChannel ch = k.channel();
            if (ch instanceof KuSelectorProvider.PollableChannel) {
                KuSelectorProvider.PollableChannel pch = (KuSelectorProvider.PollableChannel) ch;
                int fd = pch.nativeFd();
                if ((interest & SelectionKey.OP_CONNECT) != 0 && pch.isConnectReady()) {
                    ready |= SelectionKey.OP_CONNECT;
                }
                if ((interest & SelectionKey.OP_WRITE) != 0 && pch.isWriteReady()) {
                    ready |= SelectionKey.OP_WRITE;
                }
                if ((interest & (SelectionKey.OP_READ | SelectionKey.OP_ACCEPT)) != 0 && fd >= 0) {
                    int pr = KuNet.pollRead(fd, 0);
                    if (pr != 0) {
                        if ((interest & SelectionKey.OP_READ) != 0) ready |= SelectionKey.OP_READ;
                        if ((interest & SelectionKey.OP_ACCEPT) != 0) ready |= SelectionKey.OP_ACCEPT;
                    }
                }
            }
            if (ready != 0) {
                k.setReadyOps(ready);
                if (mSelectedKeys.add(k)) {
                    newlyReady++;
                }
            }
        }
        return newlyReady;
    }

    private void processCancelledKeys() {
        Set<SelectionKey> cancelled = cancelledKeys();
        SelectionKey[] snapshot;
        synchronized (cancelled) {
            if (cancelled.isEmpty()) return;
            snapshot = cancelled.toArray(new SelectionKey[cancelled.size()]);
            cancelled.clear();
        }
        synchronized (mKeys) {
            for (int i = 0; i < snapshot.length; i++) {
                SelectionKey k = snapshot[i];
                mKeys.remove(k);
                mSelectedKeys.remove(k);
                if (k instanceof AbstractSelectionKey) {
                    deregister((AbstractSelectionKey) k);
                }
            }
        }
    }

    @Override
    public Selector wakeup() {
        synchronized (mWakeupLock) {
            mWokenUp = true;
            mWakeupLock.notifyAll();
        }
        return this;
    }

    @Override
    protected void implCloseSelector() throws IOException {
        wakeup();
        synchronized (mKeys) {
            for (SelectionKey k : mKeys) {
                if (k instanceof AbstractSelectionKey) {
                    ((AbstractSelectionKey) k).invalidate();
                    deregister((AbstractSelectionKey) k);
                }
            }
            mKeys.clear();
            mSelectedKeys.clear();
        }
    }

    @Override
    protected SelectionKey register(AbstractSelectableChannel ch, int ops, Object att) {
        KuSelectionKey key = new KuSelectionKey(ch, this, ops);
        key.attach(att);
        synchronized (mKeys) {
            mKeys.add(key);
        }
        wakeup();
        return key;
    }

    private static final class KuSelectionKey extends AbstractSelectionKey {
        private final SelectableChannel channel;
        private final KuSelector selector;
        private volatile int interestOps;
        private volatile int readyOps;

        KuSelectionKey(SelectableChannel channel, KuSelector selector, int ops) {
            this.channel = channel;
            this.selector = selector;
            this.interestOps = ops;
        }

        @Override public SelectableChannel channel() { return channel; }
        @Override public Selector selector() { return selector; }

        int interestOpsNoCheck() { return interestOps; }

        @Override
        public int interestOps() {
            if (!isValid()) throw new CancelledKeyException();
            return interestOps;
        }

        @Override
        public SelectionKey interestOps(int ops) {
            if (!isValid()) throw new CancelledKeyException();
            if ((ops & ~channel.validOps()) != 0) throw new IllegalArgumentException();
            interestOps = ops;
            selector.wakeup();
            return this;
        }

        @Override
        public int readyOps() {
            if (!isValid()) throw new CancelledKeyException();
            return readyOps;
        }

        void setReadyOps(int ops) {
            readyOps = ops;
        }
    }
}
