package java.nio.channels.spi;

import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.SocketAddress;
import java.net.SocketOption;
import java.nio.ByteBuffer;
import java.nio.channels.AlreadyConnectedException;
import java.nio.channels.ClosedChannelException;
import java.nio.channels.NotYetConnectedException;
import java.nio.channels.SocketChannel;
import java.nio.channels.UnresolvedAddressException;
import libcore.io.KuNet;

final class KuSocketChannel extends SocketChannel implements KuSelectorProvider.PollableChannel {
    private int mFd = -1;
    private boolean mConnected;
    private boolean mConnectPending;
    private boolean mInputShutdown;
    private boolean mOutputShutdown;
    private SocketAddress mLocalAddress;
    private SocketAddress mRemoteAddress;
    private Socket mSocketAdapter;

    KuSocketChannel(SelectorProvider provider) {
        super(provider);
    }

    KuSocketChannel(SelectorProvider provider, int acceptedFd, InetSocketAddress remote) {
        super(provider);
        mFd = acceptedFd;
        mConnected = true;
        mRemoteAddress = remote;
    }

    @Override public int nativeFd() { return mFd; }
    @Override public boolean isConnectReady() { return mConnectPending || mConnected; }
    @Override public boolean isWriteReady() { return mConnected && !mOutputShutdown && mFd >= 0; }

    private void ensureFd(int family) throws IOException {
        if (mFd >= 0) return;
        int fd = KuNet.socket(family, KuNet.SOCK_STREAM);
        if (fd < 0) throw new IOException("socket() failed: errno=" + (-fd));
        mFd = fd;
    }

    @Override
    public synchronized SocketChannel bind(SocketAddress local) throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        InetSocketAddress isa = local == null ? new InetSocketAddress(0) : (InetSocketAddress) local;
        if (isa.isUnresolved()) throw new UnresolvedAddressException();
        InetAddress addr = isa.getAddress();
        byte[] raw = (addr == null || addr.isAnyLocalAddress()) ? null : addr.getAddress();
        int family = (raw != null && raw.length == 16) ? KuNet.AF_INET6 : KuNet.AF_INET;
        ensureFd(family);
        int rc = KuNet.bind(mFd, raw, isa.getPort());
        if (rc < 0) throw new IOException("bind() failed: errno=" + (-rc));
        mLocalAddress = getLocalAddress();
        return this;
    }

    @Override
    public synchronized <T> SocketChannel setOption(SocketOption<T> name, T value) throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mFd >= 0) KuSelectorProvider.applySocketOption(mFd, name, value);
        return this;
    }

    @Override
    public synchronized SocketChannel shutdownInput() throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mFd >= 0 && !mInputShutdown) {
            KuNet.shutdown(mFd, KuNet.SHUT_RD);
            mInputShutdown = true;
        }
        return this;
    }

    @Override
    public synchronized SocketChannel shutdownOutput() throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mFd >= 0 && !mOutputShutdown) {
            KuNet.shutdown(mFd, KuNet.SHUT_WR);
            mOutputShutdown = true;
        }
        return this;
    }

    @Override
    public synchronized Socket socket() {
        if (mSocketAdapter == null) mSocketAdapter = new Socket();
        return mSocketAdapter;
    }

    @Override public synchronized boolean isConnected() { return mConnected && isOpen(); }
    @Override public synchronized boolean isConnectionPending() { return mConnectPending && isOpen(); }

    @Override
    public synchronized boolean connect(SocketAddress remote) throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mConnected) throw new AlreadyConnectedException();
        if (!(remote instanceof InetSocketAddress)) {
            throw new IllegalArgumentException("Unsupported SocketAddress: " + remote);
        }
        InetSocketAddress isa = (InetSocketAddress) remote;
        if (isa.isUnresolved()) throw new UnresolvedAddressException();
        byte[] raw = isa.getAddress().getAddress();
        int family = raw.length == 16 ? KuNet.AF_INET6 : KuNet.AF_INET;
        ensureFd(family);
        int rc = KuNet.connect(mFd, raw, isa.getPort(), 15000);
        if (rc < 0) throw new IOException("connect() failed: errno=" + (-rc));
        mRemoteAddress = isa;
        mConnected = true;
        mConnectPending = false;
        return true;
    }

    @Override
    public synchronized boolean finishConnect() throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mConnected) {
            mConnectPending = false;
            return true;
        }
        throw new NotYetConnectedException();
    }

    @Override
    public synchronized SocketAddress getRemoteAddress() throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mRemoteAddress != null) return mRemoteAddress;
        if (mFd < 0) return null;
        byte[] peer = new byte[KuNet.PEER_BYTES];
        return KuNet.sockname(mFd, peer, true) >= 0 ? KuSelectorProvider.decodePeer(peer) : null;
    }

    @Override
    public synchronized SocketAddress getLocalAddress() throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mFd < 0) return mLocalAddress;
        byte[] peer = new byte[KuNet.PEER_BYTES];
        InetSocketAddress decoded = KuNet.sockname(mFd, peer, false) >= 0
                ? KuSelectorProvider.decodePeer(peer) : null;
        return decoded != null ? decoded : mLocalAddress;
    }

    @Override
    public int read(ByteBuffer dst) throws IOException {
        if (dst == null) throw new NullPointerException("dst");
        if (!isOpen()) throw new ClosedChannelException();
        if (!mConnected || mFd < 0) throw new NotYetConnectedException();
        if (mInputShutdown) return -1;
        int want = dst.remaining();
        if (want == 0) return 0;
        if (!isBlocking()) {
            int pr = KuNet.pollRead(mFd, 0);
            if (pr == 0) return 0;
        }
        byte[] tmp = new byte[Math.min(want, 65536)];
        int n = KuNet.read(mFd, tmp, 0, tmp.length, isBlocking() ? 0 : 1);
        if (n == -KuNet.ETIMEDOUT) return 0;
        if (n < 0) throw new IOException("read() failed: errno=" + (-n));
        if (n == 0) return -1;
        dst.put(tmp, 0, n);
        return n;
    }

    @Override
    public long read(ByteBuffer[] dsts, int offset, int length) throws IOException {
        long total = 0L;
        for (int i = offset; i < offset + length; i++) {
            if (!dsts[i].hasRemaining()) continue;
            int n = read(dsts[i]);
            if (n < 0) return total == 0L ? -1L : total;
            total += n;
            if (dsts[i].hasRemaining()) break;
        }
        return total;
    }

    @Override
    public int write(ByteBuffer src) throws IOException {
        if (src == null) throw new NullPointerException("src");
        if (!isOpen()) throw new ClosedChannelException();
        if (!mConnected || mFd < 0) throw new NotYetConnectedException();
        int n = src.remaining();
        if (n == 0) return 0;
        byte[] tmp = new byte[n];
        src.get(tmp, 0, n);
        int written = KuNet.write(mFd, tmp, 0, n);
        if (written < 0) throw new IOException("write() failed: errno=" + (-written));
        return written;
    }

    @Override
    public long write(ByteBuffer[] srcs, int offset, int length) throws IOException {
        long total = 0L;
        for (int i = offset; i < offset + length; i++) {
            total += write(srcs[i]);
        }
        return total;
    }

    @Override
    protected synchronized void implCloseSelectableChannel() throws IOException {
        if (mFd >= 0) {
            KuNet.close(mFd);
            mFd = -1;
        }
        mConnected = false;
        mConnectPending = false;
    }

    @Override
    protected void implConfigureBlocking(boolean block) throws IOException {}
}
