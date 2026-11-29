package java.util.concurrent;

import java.util.ArrayList;
import java.util.Collection;
import java.util.Iterator;
import java.util.List;

/** Default ExecutorService methods built on execute() and FutureTask. */
public abstract class AbstractExecutorService implements ExecutorService {

    public AbstractExecutorService() {}

    protected <T> RunnableFuture<T> newTaskFor(Runnable runnable, T value) {
        return new FutureTask<T>(runnable, value);
    }

    protected <T> RunnableFuture<T> newTaskFor(Callable<T> callable) {
        return new FutureTask<T>(callable);
    }

    @Override
    public Future<?> submit(Runnable task) {
        if (task == null) throw new NullPointerException();
        RunnableFuture<Void> future = newTaskFor(task, null);
        execute(future);
        return future;
    }

    @Override
    public <T> Future<T> submit(Runnable task, T result) {
        if (task == null) throw new NullPointerException();
        RunnableFuture<T> future = newTaskFor(task, result);
        execute(future);
        return future;
    }

    @Override
    public <T> Future<T> submit(Callable<T> task) {
        if (task == null) throw new NullPointerException();
        RunnableFuture<T> future = newTaskFor(task);
        execute(future);
        return future;
    }

    public <T> List<Future<T>> invokeAll(Collection<? extends Callable<T>> tasks)
            throws InterruptedException {
        if (tasks == null) throw new NullPointerException();
        List<Future<T>> futures = new ArrayList<Future<T>>(tasks.size());
        try {
            for (Callable<T> task : tasks) {
                RunnableFuture<T> future = newTaskFor(task);
                futures.add(future);
                execute(future);
            }
            for (Future<T> future : futures) {
                if (!future.isDone()) {
                    try {
                        future.get();
                    } catch (CancellationException | ExecutionException ignored) {
                    }
                }
            }
            return futures;
        } catch (Throwable t) {
            for (Future<T> future : futures) future.cancel(true);
            throw t;
        }
    }

    public <T> List<Future<T>> invokeAll(Collection<? extends Callable<T>> tasks, long timeout, TimeUnit unit)
            throws InterruptedException {
        if (tasks == null || unit == null) throw new NullPointerException();
        final long deadline = System.nanoTime() + unit.toNanos(timeout);
        List<Future<T>> futures = new ArrayList<Future<T>>(tasks.size());
        for (Callable<T> task : tasks) futures.add(newTaskFor(task));
        try {
            for (Future<T> future : futures) {
                if (System.nanoTime() - deadline >= 0) return cancelAll(futures);
                execute((Runnable) future);
            }
            for (Future<T> future : futures) {
                if (future.isDone()) continue;
                final long remaining = deadline - System.nanoTime();
                if (remaining <= 0) return cancelAll(futures);
                try {
                    future.get(remaining, TimeUnit.NANOSECONDS);
                } catch (CancellationException | ExecutionException ignored) {
                } catch (TimeoutException timedOut) {
                    return cancelAll(futures);
                }
            }
            return futures;
        } catch (Throwable t) {
            cancelAll(futures);
            throw t;
        }
    }

    private static <T> List<Future<T>> cancelAll(List<Future<T>> futures) {
        for (Future<T> future : futures) future.cancel(true);
        return futures;
    }

    public <T> T invokeAny(Collection<? extends Callable<T>> tasks)
            throws InterruptedException, ExecutionException {
        try {
            return doInvokeAny(tasks, false, 0);
        } catch (TimeoutException cannotHappen) {
            throw new AssertionError(cannotHappen);
        }
    }

    public <T> T invokeAny(Collection<? extends Callable<T>> tasks, long timeout, TimeUnit unit)
            throws InterruptedException, ExecutionException, TimeoutException {
        if (unit == null) throw new NullPointerException();
        return doInvokeAny(tasks, true, unit.toNanos(timeout));
    }

    /** Runs the tasks until one completes normally; failures are reported if all fail. */
    private <T> T doInvokeAny(Collection<? extends Callable<T>> tasks, boolean timed, long nanos)
            throws InterruptedException, ExecutionException, TimeoutException {
        if (tasks == null) throw new NullPointerException();
        if (tasks.isEmpty()) throw new IllegalArgumentException();
        final long deadline = timed ? System.nanoTime() + nanos : 0L;
        final BlockingQueue<Future<T>> done = new LinkedBlockingQueue<Future<T>>();
        final List<Future<T>> futures = new ArrayList<Future<T>>(tasks.size());
        try {
            for (final Callable<T> task : tasks) {
                if (task == null) throw new NullPointerException();
                final RunnableFuture<T> future = newTaskFor(task);
                final RunnableFuture<T> tracked = new FutureTask<T>(new Runnable() {
                    @Override
                    public void run() {
                        future.run();
                        done.add(future);
                    }
                }, null) {
                    @Override
                    public boolean cancel(boolean mayInterrupt) {
                        future.cancel(mayInterrupt);
                        return super.cancel(mayInterrupt);
                    }
                };
                futures.add(future);
                execute(tracked);
            }
            ExecutionException failure = null;
            for (int remaining = futures.size(); remaining > 0; remaining--) {
                Future<T> finished;
                if (timed) {
                    finished = done.poll(deadline - System.nanoTime(), TimeUnit.NANOSECONDS);
                    if (finished == null) throw new TimeoutException();
                } else {
                    finished = done.take();
                }
                try {
                    return finished.get();
                } catch (ExecutionException e) {
                    failure = e;
                } catch (RuntimeException e) {
                    failure = new ExecutionException(e);
                }
            }
            throw failure != null ? failure : new ExecutionException((Throwable) null);
        } finally {
            for (Iterator<Future<T>> it = futures.iterator(); it.hasNext(); ) it.next().cancel(true);
        }
    }
}
