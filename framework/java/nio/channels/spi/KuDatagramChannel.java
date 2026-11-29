package java.nio.channels.spi;

import java.io.IOException;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.SocketAddress;
import java.net.SocketOption;
import java.nio.ByteBuffer;
import java.nio.channels.ClosedChannelException;
import java.nio.channels.DatagramChannel;
import java.nio.channels.NotYetConnectedException;
import java.nio.channels.UnresolvedAddressException;
import libcore.io.KuNet;

final class KuDatagramChannel extends DatagramChannel implements KuSelectorProvider.PollableChannel {
    private int mFd = -1;
    private boolean mConnected;
    private SocketAddress mLocalAddress;
    private InetSocketAddress mRemoteAddress;
    private DatagramSocket mSocketAdapter;

    KuDatagramChannel(SelectorProvider provider) {
        super(provider);
    }

    @Override public int nativeFd() { return mFd; }
    @Override public boolean isConnectReady() { return false; }
    @Override public boolean isWriteReady() { return isOpen(); }

    private void ensureFd(int family) throws IOException {
        if (mFd >= 0) return;
        int fd = KuNet.socket(family, KuNet.SOCK_DGRAM);
        if (fd < 0) throw new IOException("socket() failed: errno=" + (-fd));
        mFd = fd;
    }

    @Override
    public synchronized DatagramChannel bind(SocketAddress local) throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        InetSocketAddress isa = local == null ? new InetSocketAddress(0) : (InetSocketAddress) local;
        if (isa.isUnresolved()) throw new UnresolvedAddressException();
        InetAddress addr = isa.getAddress();
        byte[] raw = (addr == null || addr.isAnyLocalAddress()) ? null : addr.getAddress();
        int family = (raw != null && raw.length == 16) ? KuNet.AF_INET6 : KuNet.AF_INET;
        ensureFd(family);
        KuNet.setOption(mFd, KuNet.SOL_SOCKET, KuNet.SO_REUSEADDR, 1);
        int rc = KuNet.bind(mFd, raw, isa.getPort());
        if (rc < 0) throw new IOException("bind() failed: errno=" + (-rc));
        mLocalAddress = getLocalAddress();
        return this;
    }

    @Override
    public synchronized <T> DatagramChannel setOption(SocketOption<T> name, T value) throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mFd >= 0) KuSelectorProvider.applySocketOption(mFd, name, value);
        return this;
    }

    @Override
    public synchronized DatagramSocket socket() {
        if (mSocketAdapter == null) {
            try { mSocketAdapter = new DatagramSocket((SocketAddress) null); } catch (IOException ignored) {}
        }
        return mSocketAdapter;
    }

    @Override public synchronized boolean isConnected() { return mConnected && isOpen(); }

    @Override
    public synchronized DatagramChannel connect(SocketAddress remote) throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (!(remote instanceof InetSocketAddress)) throw new IllegalArgumentException();
        InetSocketAddress isa = (InetSocketAddress) remote;
        if (isa.isUnresolved()) throw new UnresolvedAddressException();
        byte[] raw = isa.getAddress().getAddress();
        int family = raw.length == 16 ? KuNet.AF_INET6 : KuNet.AF_INET;
        ensureFd(family);
        int rc = KuNet.connect(mFd, raw, isa.getPort(), 0);
        if (rc < 0) throw new IOException("connect() failed: errno=" + (-rc));
        mRemoteAddress = isa;
        mConnected = true;
        return this;
    }

    @Override
    public synchronized DatagramChannel disconnect() throws IOException {
        mRemoteAddress = null;
        mConnected = false;
        return this;
    }

    @Override
    public synchronized SocketAddress getRemoteAddress() throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        return mRemoteAddress;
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
    public SocketAddress receive(ByteBuffer dst) throws IOException {
        if (dst == null) throw new NullPointerException("dst");
        if (!isOpen()) throw new ClosedChannelException();
        ensureFd(KuNet.AF_INET);
        if (!isBlocking() && KuNet.pollRead(mFd, 0) == 0) return null;
        byte[] tmp = new byte[Math.max(dst.remaining(), 1)];
        byte[] peer = new byte[KuNet.PEER_BYTES];
        int n = KuNet.recvFrom(mFd, tmp, 0, dst.remaining(), isBlocking() ? 0 : 1, peer);
        if (n == -KuNet.ETIMEDOUT) return null;
        if (n < 0) throw new IOException("recvFrom() failed: errno=" + (-n));
        if (n > 0) dst.put(tmp, 0, n);
        return KuSelectorProvider.decodePeer(peer);
    }

    @Override
    public int send(ByteBuffer src, SocketAddress target) throws IOException {
        if (src == null) throw new NullPointerException("src");
        if (!isOpen()) throw new ClosedChannelException();
        if (!(target instanceof InetSocketAddress)) throw new IllegalArgumentException();
        InetSocketAddress isa = (InetSocketAddress) target;
        if (isa.isUnresolved()) throw new UnresolvedAddressException();
        byte[] raw = isa.getAddress().getAddress();
        ensureFd(raw.length == 16 ? KuNet.AF_INET6 : KuNet.AF_INET);
        int n = src.remaining();
        byte[] tmp = new byte[n];
        src.get(tmp, 0, n);
        int sent = KuNet.sendTo(mFd, tmp, 0, n, raw, isa.getPort());
        if (sent < 0) throw new IOException("sendTo() failed: errno=" + (-sent));
        return sent;
    }

    @Override
    public int read(ByteBuffer dst) throws IOException {
        if (!mConnected) throw new NotYetConnectedException();
        int before = dst.position();
        SocketAddress from = receive(dst);
        return from == null ? 0 : (dst.position() - before);
    }

    @Override
    public long read(ByteBuffer[] dsts, int offset, int length) throws IOException {
        long total = 0L;
        for (int i = offset; i < offset + length; i++) {
            int n = read(dsts[i]);
            if (n <= 0) break;
            total += n;
        }
        return total;
    }

    @Override
    public int write(ByteBuffer src) throws IOException {
        if (!mConnected || mRemoteAddress == null) throw new NotYetConnectedException();
        return send(src, mRemoteAddress);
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
    }

    @Override
    protected void implConfigureBlocking(boolean block) throws IOException {}
}
