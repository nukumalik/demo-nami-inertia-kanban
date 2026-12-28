import { useEffect, useMemo, useState, type FormEvent } from "react"
import { router } from "@inertiajs/react"
import {
  DndContext,
  DragOverlay,
  KeyboardSensor,
  PointerSensor,
  closestCorners,
  useDroppable,
  useSensor,
  useSensors,
  type DragEndEvent,
  type DragStartEvent,
} from "@dnd-kit/core"
import { SortableContext, sortableKeyboardCoordinates, verticalListSortingStrategy } from "@dnd-kit/sortable"
import { Plus, Search, X } from "lucide-react"
import { IssueCard } from "@/components/IssueCard"
import { Layout } from "@/components/Layout"
import { Button } from "@/components/ui/button"
import {
  Dialog,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogHeader,
  DialogTitle,
} from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { Label } from "@/components/ui/label"
import {
  Select,
  SelectContent,
  SelectItem,
  SelectTrigger,
  SelectValue,
} from "@/components/ui/select"
import { Textarea } from "@/components/ui/textarea"
import { cn } from "@/lib/utils"
import type { Counts, Filters, Issue, IssuePriority, IssueStatus } from "@/types"

interface BoardProps {
  issues: Issue[]
  filters: Filters
  counts: Counts
}

const COLUMNS: { key: IssueStatus; label: string; dotClass: string }[] = [
  { key: "todo", label: "Todo", dotClass: "bg-stone-400 dark:bg-stone-500" },
  { key: "doing", label: "Doing", dotClass: "bg-blue-500 dark:bg-blue-400" },
  { key: "done", label: "Done", dotClass: "bg-emerald-500 dark:bg-emerald-400" },
]

function KanbanColumn({
  colKey,
  label,
  dotClass,
  items,
  onEdit,
  onMove,
  onDelete,
}: {
  colKey: IssueStatus
  label: string
  dotClass: string
  items: Issue[]
  onEdit: (issue: Issue) => void
  onMove: (issue: Issue, status: IssueStatus) => void
  onDelete: (issue: Issue) => void
}) {
  const { setNodeRef, isOver } = useDroppable({ id: `col:${colKey}` })

  return (
    <section
      ref={setNodeRef}
      aria-label={`${label} column`}
      className={cn(
        "flex min-h-[280px] flex-col rounded-xl border border-border/70 bg-secondary/65 p-3 transition-colors duration-150",
        isOver && "bg-accent/60 ring-2 ring-primary/40"
      )}
    >
      <div className="mb-3 flex items-center justify-between px-1">
        <div className="flex items-center gap-2">
          <span className={cn("h-2.5 w-2.5 rounded-full", dotClass)} />
          <h2 className="text-sm font-semibold">{label}</h2>
        </div>
        <span className="rounded-md bg-card px-2 py-0.5 text-xs font-medium text-muted-foreground border border-border/70 tabular-nums">
          {items.length}
        </span>
      </div>

      <SortableContext items={items.map((i) => i.id)} strategy={verticalListSortingStrategy}>
        <div className="flex flex-1 flex-col gap-2.5">
          {items.length === 0 ? (
            <div className="flex flex-1 items-center justify-center rounded-lg border border-dashed border-border p-6 text-center text-xs text-muted-foreground">
              No issues here yet — drag a card or create one.
            </div>
          ) : (
            items.map((issue) => (
              <IssueCard
                key={issue.id}
                issue={issue}
                onEdit={onEdit}
                onMove={onMove}
                onDelete={onDelete}
              />
            ))
          )}
        </div>
      </SortableContext>
    </section>
  )
}

export default function BoardIndex({ issues, filters, counts }: BoardProps) {
  const [localIssues, setLocalIssues] = useState<Issue[]>(issues)
  const [activeIssue, setActiveIssue] = useState<Issue | null>(null)
  const [searchText, setSearchText] = useState<string>(filters.q ?? "")
  const [statusFilter, setStatusFilter] = useState<string>(filters.status || "all")

  // Dialog state
  const [dialogOpen, setDialogOpen] = useState(false)
  const [editing, setEditing] = useState<Issue | null>(null)
  const [title, setTitle] = useState("")
  const [description, setDescription] = useState("")
  const [issueStatus, setIssueStatus] = useState<IssueStatus>("todo")
  const [priority, setPriority] = useState<IssuePriority>("medium")
  const [attachment, setAttachment] = useState<File | null>(null)
  const [formError, setFormError] = useState("")
  const [submitting, setSubmitting] = useState(false)

  useEffect(() => {
    setLocalIssues(issues)
  }, [issues])

  // Debounced search filter sync
  useEffect(() => {
    const normalized = searchText.trim()
    if (normalized === (filters.q ?? "")) return
    const timer = window.setTimeout(() => {
      router.get(
        "/board",
        {
          q: normalized || undefined,
          status: statusFilter === "all" ? undefined : statusFilter,
        },
        { preserveState: true, preserveScroll: true, replace: true }
      )
    }, 260)
    return () => window.clearTimeout(timer)
  }, [searchText, statusFilter, filters.q])

  const grouped = useMemo(() => {
    const map: Record<IssueStatus, Issue[]> = { todo: [], doing: [], done: [] }
    for (const item of localIssues) {
      map[item.status].push(item)
    }
    for (const key of ["todo", "doing", "done"] as IssueStatus[]) {
      map[key].sort((a, b) => a.position - b.position || a.id - b.id)
    }
    return map
  }, [localIssues])

  const sensors = useSensors(
    useSensor(PointerSensor, { activationConstraint: { distance: 6 } }),
    useSensor(KeyboardSensor, { coordinateGetter: sortableKeyboardCoordinates })
  )

  const handleStatusFilterChange = (val: string) => {
    setStatusFilter(val)
    router.get(
      "/board",
      {
        q: searchText.trim() || undefined,
        status: val === "all" ? undefined : val,
      },
      { preserveState: true, preserveScroll: true, replace: true }
    )
  }

  const clearFilters = () => {
    setSearchText("")
    setStatusFilter("all")
    router.get("/board", {}, { preserveState: true, preserveScroll: true, replace: true })
  }

  const openCreateDialog = () => {
    setEditing(null)
    setTitle("")
    setDescription("")
    setIssueStatus("todo")
    setPriority("medium")
    setAttachment(null)
    setFormError("")
    setDialogOpen(true)
  }

  const openEditDialog = (issue: Issue) => {
    setEditing(issue)
    setTitle(issue.title)
    setDescription(issue.description)
    setIssueStatus(issue.status)
    setPriority(issue.priority)
    setAttachment(null)
    setFormError("")
    setDialogOpen(true)
  }

  const handleDialogSubmit = (e: FormEvent) => {
    e.preventDefault()
    if (!title.trim()) {
      setFormError("Issue title is required.")
      return
    }
    setFormError("")
    setSubmitting(true)

    if (editing) {
      router.patch(
        `/issues/${editing.id}`,
        {
          title: title.trim(),
          description: description.trim(),
          status: issueStatus,
          priority,
        },
        {
          preserveScroll: true,
          onSuccess: () => setDialogOpen(false),
          onFinish: () => setSubmitting(false),
        }
      )
      return
    }

    const fd = new FormData()
    fd.append("title", title.trim())
    fd.append("description", description.trim())
    fd.append("status", issueStatus)
    fd.append("priority", priority)
    if (attachment) {
      fd.append("attachment", attachment)
    }

    router.post("/issues", fd, {
      forceFormData: true,
      preserveScroll: true,
      onSuccess: () => setDialogOpen(false),
      onFinish: () => setSubmitting(false),
    })
  }

  const persistMove = (issueId: number, targetStatus: IssueStatus, targetPos: number) => {
    const previous = localIssues
    setLocalIssues((prev) => {
      const moving = prev.find((i) => i.id === issueId)
      if (!moving) return prev
      const rest = prev.filter((i) => i.id !== issueId)
      const targetItems = rest
        .filter((i) => i.status === targetStatus)
        .sort((a, b) => a.position - b.position || a.id - b.id)
      const clamped = Math.max(0, Math.min(targetPos, targetItems.length))
      targetItems.splice(clamped, 0, { ...moving, status: targetStatus, position: clamped })
      const reindexedTarget = targetItems.map((item, idx) => ({ ...item, position: idx }))
      const others = rest.filter((i) => i.status !== targetStatus)
      return [...others, ...reindexedTarget]
    })

    router.patch(
      `/issues/${issueId}`,
      { status: targetStatus, position: targetPos },
      {
        preserveScroll: true,
        onError: () => setLocalIssues(previous),
      }
    )
  }

  const handleQuickMove = (issue: Issue, targetStatus: IssueStatus) => {
    const targetLen = grouped[targetStatus].length
    persistMove(issue.id, targetStatus, targetLen)
  }

  const handleDelete = (issue: Issue) => {
    router.delete(`/issues/${issue.id}`, { preserveScroll: true })
  }

  const handleDragStart = (event: DragStartEvent) => {
    const found = localIssues.find((i) => i.id === Number(event.active.id)) ?? null
    setActiveIssue(found)
  }

  const handleDragEnd = (event: DragEndEvent) => {
    setActiveIssue(null)
    const { active, over } = event
    if (!over) return

    const activeId = Number(active.id)
    const moving = localIssues.find((i) => i.id === activeId)
    if (!moving) return

    const overIdStr = String(over.id)
    let targetStatus: IssueStatus = moving.status
    let targetPos = grouped[moving.status].length

    if (overIdStr.startsWith("col:")) {
      targetStatus = overIdStr.slice(4) as IssueStatus
      targetPos = grouped[targetStatus].filter((i) => i.id !== activeId).length
    } else {
      const overId = Number(over.id)
      const overIssue = localIssues.find((i) => i.id === overId)
      if (!overIssue) return
      targetStatus = overIssue.status
      const colList = grouped[targetStatus].filter((i) => i.id !== activeId)
      const idx = colList.findIndex((i) => i.id === overId)
      targetPos = idx >= 0 ? idx : colList.length
    }

    if (moving.status === targetStatus && moving.position === targetPos) return
    persistMove(activeId, targetStatus, targetPos)
  }

  const hasFilters = searchText.trim() !== "" || statusFilter !== "all"

  return (
    <Layout>
      <div className="mb-6 flex flex-col gap-4 sm:flex-row sm:items-center sm:justify-between">
        <div>
          <h1 className="text-2xl font-semibold tracking-tight">My Board</h1>
          <p className="mt-1 text-sm text-muted-foreground tabular-nums">
            {counts.total} total · {counts.todo} todo · {counts.doing} doing · {counts.done} done
          </p>
        </div>

        <Button onClick={openCreateDialog} className="w-full sm:w-auto">
          <Plus className="h-4 w-4" />
          New Issue
        </Button>
      </div>

      <div className="mb-5 flex flex-col gap-3 sm:flex-row sm:items-center">
        <div className="relative flex-1 max-w-md">
          <Search className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-muted-foreground" />
          <Input
            type="search"
            placeholder="Search issues..."
            value={searchText}
            onChange={(e) => setSearchText(e.target.value)}
            className="pl-9"
          />
        </div>

        <div className="flex items-center gap-2">
          <Select value={statusFilter} onValueChange={handleStatusFilterChange}>
            <SelectTrigger className="w-[150px]" aria-label="Filter by status">
              <SelectValue placeholder="All statuses" />
            </SelectTrigger>
            <SelectContent>
              <SelectItem value="all">All statuses</SelectItem>
              <SelectItem value="todo">Todo</SelectItem>
              <SelectItem value="doing">Doing</SelectItem>
              <SelectItem value="done">Done</SelectItem>
            </SelectContent>
          </Select>

          {hasFilters && (
            <Button variant="ghost" size="sm" onClick={clearFilters}>
              <X className="h-3.5 w-3.5" />
              Clear
            </Button>
          )}
        </div>
      </div>

      <DndContext
        sensors={sensors}
        collisionDetection={closestCorners}
        onDragStart={handleDragStart}
        onDragEnd={handleDragEnd}
      >
        <div className="grid grid-cols-1 items-start gap-4 md:grid-cols-3">
          {COLUMNS.map((col) => (
            <KanbanColumn
              key={col.key}
              colKey={col.key}
              label={col.label}
              dotClass={col.dotClass}
              items={grouped[col.key]}
              onEdit={openEditDialog}
              onMove={handleQuickMove}
              onDelete={handleDelete}
            />
          ))}
        </div>

        <DragOverlay>
          {activeIssue ? <IssueCard issue={activeIssue} isOverlay /> : null}
        </DragOverlay>
      </DndContext>

      <Dialog open={dialogOpen} onOpenChange={setDialogOpen}>
        <DialogContent>
          <DialogHeader>
            <DialogTitle>{editing ? "Edit issue" : "Create new issue"}</DialogTitle>
            <DialogDescription>
              {editing
                ? "Update issue details, status, or priority."
                : "Add a task to your Kanban board with an optional attachment."}
            </DialogDescription>
          </DialogHeader>

          <form onSubmit={handleDialogSubmit} className="space-y-4">
            {formError && (
              <p className="text-xs font-medium text-destructive">{formError}</p>
            )}

            <div className="space-y-1.5">
              <Label htmlFor="issue-title">Title</Label>
              <Input
                id="issue-title"
                required
                placeholder="Ship single-binary Kanban demo"
                value={title}
                onChange={(e) => setTitle(e.target.value)}
              />
            </div>

            <div className="space-y-1.5">
              <Label htmlFor="issue-desc">Description</Label>
              <Textarea
                id="issue-desc"
                placeholder="Add context, acceptance notes, or links..."
                value={description}
                onChange={(e) => setDescription(e.target.value)}
              />
            </div>

            <div className="grid grid-cols-2 gap-3">
              <div className="space-y-1.5">
                <Label>Status</Label>
                <Select
                  value={issueStatus}
                  onValueChange={(v) => setIssueStatus(v as IssueStatus)}
                >
                  <SelectTrigger>
                    <SelectValue />
                  </SelectTrigger>
                  <SelectContent>
                    <SelectItem value="todo">Todo</SelectItem>
                    <SelectItem value="doing">Doing</SelectItem>
                    <SelectItem value="done">Done</SelectItem>
                  </SelectContent>
                </Select>
              </div>

              <div className="space-y-1.5">
                <Label>Priority</Label>
                <Select
                  value={priority}
                  onValueChange={(v) => setPriority(v as IssuePriority)}
                >
                  <SelectTrigger>
                    <SelectValue />
                  </SelectTrigger>
                  <SelectContent>
                    <SelectItem value="low">Low</SelectItem>
                    <SelectItem value="medium">Medium</SelectItem>
                    <SelectItem value="high">High</SelectItem>
                  </SelectContent>
                </Select>
              </div>
            </div>

            {!editing && (
              <div className="space-y-1.5">
                <Label htmlFor="issue-file">Attachment (optional)</Label>
                <Input
                  id="issue-file"
                  type="file"
                  accept=".png,.jpg,.jpeg,.webp,.pdf,.txt"
                  onChange={(e) => setAttachment(e.target.files?.[0] ?? null)}
                />
                <p className="text-[11px] text-muted-foreground">
                  Max 2 MiB · PNG, JPG, WEBP, PDF, TXT
                </p>
              </div>
            )}

            <DialogFooter>
              <Button
                type="button"
                variant="outline"
                onClick={() => setDialogOpen(false)}
                disabled={submitting}
              >
                Cancel
              </Button>
              <Button type="submit" disabled={submitting}>
                {submitting ? "Saving..." : editing ? "Save changes" : "Create issue"}
              </Button>
            </DialogFooter>
          </form>
        </DialogContent>
      </Dialog>
    </Layout>
  )
}
