package java.nio.channels.spi;

import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.SocketAddress;
import java.net.SocketOption;
import java.nio.channels.ClosedChannelException;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;
import java.nio.channels.UnresolvedAddressException;
import libcore.io.KuNet;

final class KuServerSocketChannel extends ServerSocketChannel implements KuSelectorProvider.PollableChannel {
    private int mFd = -1;
    private SocketAddress mLocalAddress;
    private ServerSocket mServerAdapter;

    KuServerSocketChannel(SelectorProvider provider) {
        super(provider);
    }

    @Override public int nativeFd() { return mFd; }
    @Override public boolean isConnectReady() { return false; }
    @Override public boolean isWriteReady() { return false; }

    @Override
    public synchronized ServerSocketChannel bind(SocketAddress local, int backlog) throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        InetSocketAddress isa = local == null ? new InetSocketAddress(0) : (InetSocketAddress) local;
        if (isa.isUnresolved()) throw new UnresolvedAddressException();
        InetAddress addr = isa.getAddress();
        byte[] raw = (addr == null || addr.isAnyLocalAddress()) ? null : addr.getAddress();
        int family = (raw != null && raw.length == 16) ? KuNet.AF_INET6 : KuNet.AF_INET;
        if (mFd < 0) {
            int fd = KuNet.socket(family, KuNet.SOCK_STREAM);
            if (fd < 0) throw new IOException("socket() failed: errno=" + (-fd));
            mFd = fd;
            KuNet.setOption(mFd, KuNet.SOL_SOCKET, KuNet.SO_REUSEADDR, 1);
        }
        int rc = KuNet.bind(mFd, raw, isa.getPort());
        if (rc < 0) throw new IOException("bind() failed: errno=" + (-rc));
        rc = KuNet.listen(mFd, backlog > 0 ? backlog : 50);
        if (rc < 0) throw new IOException("listen() failed: errno=" + (-rc));
        mLocalAddress = getLocalAddress();
        return this;
    }

    @Override
    public synchronized <T> ServerSocketChannel setOption(SocketOption<T> name, T value) throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mFd >= 0) KuSelectorProvider.applySocketOption(mFd, name, value);
        return this;
    }

    @Override
    public synchronized ServerSocket socket() {
        if (mServerAdapter == null) {
            try { mServerAdapter = new ServerSocket(); } catch (IOException ignored) {}
        }
        return mServerAdapter;
    }

    @Override
    public SocketChannel accept() throws IOException {
        if (!isOpen()) throw new ClosedChannelException();
        if (mFd < 0) throw new IOException("ServerSocketChannel not bound");
        if (!isBlocking() && KuNet.pollRead(mFd, 0) == 0) {
            return null;
        }
        byte[] peer = new byte[KuNet.PEER_BYTES];
        int clientFd = KuNet.accept(mFd, isBlocking() ? 0 : 1, peer);
        if (clientFd == -KuNet.ETIMEDOUT) return null;
        if (clientFd < 0) throw new IOException("accept() failed: errno=" + (-clientFd));
        return new KuSocketChannel(provider(), clientFd, KuSelectorProvider.decodePeer(peer));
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
    protected synchronized void implCloseSelectableChannel() throws IOException {
        if (mFd >= 0) {
            KuNet.close(mFd);
            mFd = -1;
        }
    }

    @Override
    protected void implConfigureBlocking(boolean block) throws IOException {}
}
