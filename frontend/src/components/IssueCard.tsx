import { useSortable } from "@dnd-kit/sortable"
import { CSS } from "@dnd-kit/utilities"
import {
  ArrowRight,
  GripVertical,
  MoreHorizontal,
  Paperclip,
  Pencil,
  Trash2,
} from "lucide-react"
import { Badge } from "@/components/ui/badge"
import { Button } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuSeparator,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { cn } from "@/lib/utils"
import type { Issue, IssueStatus } from "@/types"

const IMAGE_EXTS = [".png", ".jpg", ".jpeg", ".webp"]

function isImageAttachment(filename: string | null): boolean {
  if (!filename) return false
  const lower = filename.toLowerCase()
  return IMAGE_EXTS.some((ext) => lower.endsWith(ext))
}

function formatShortDate(unixMs: number): string {
  if (!unixMs) return ""
  const d = new Date(unixMs)
  return d.toLocaleDateString(undefined, { month: "short", day: "numeric" })
}

const COLUMN_LABELS: Record<IssueStatus, string> = {
  todo: "Todo",
  doing: "Doing",
  done: "Done",
}

const PRIORITY_LABELS: Record<Issue["priority"], string> = {
  low: "Low",
  medium: "Medium",
  high: "High",
}

interface IssueCardProps {
  issue: Issue
  isOverlay?: boolean
  onEdit?: (issue: Issue) => void
  onMove?: (issue: Issue, targetStatus: IssueStatus) => void
  onDelete?: (issue: Issue) => void
}

export function IssueCard({
  issue,
  isOverlay = false,
  onEdit,
  onMove,
  onDelete,
}: IssueCardProps) {
  const { attributes, listeners, setNodeRef, transform, transition, isDragging } = useSortable({
    id: issue.id,
    data: { type: "issue", issue },
    disabled: isOverlay,
  })

  const style = isOverlay
    ? undefined
    : {
        transform: CSS.Transform.toString(transform),
        transition,
      }

  const otherColumns = (["todo", "doing", "done"] as IssueStatus[]).filter(
    (s) => s !== issue.status
  )
  const hasImage = issue.attachment_path && isImageAttachment(issue.attachment_path)

  return (
    <div
      ref={isOverlay ? undefined : setNodeRef}
      style={style}
      className={cn(
        "group relative rounded-[var(--radius)] border border-border bg-card p-3.5 text-card-foreground shadow-[0_1px_2px_rgba(28,25,23,0.04)] transition-colors hover:border-stone-300 dark:hover:border-stone-600",
        isDragging && "opacity-40 ring-1 ring-primary/30",
        isOverlay && "cursor-grabbing shadow-lg ring-2 ring-primary/20 rotate-[1deg] scale-[1.02]"
      )}
    >
      <div className="flex items-start justify-between gap-2">
        <div className="flex items-start gap-1.5 min-w-0">
          <button
            type="button"
            aria-label={`Drag ${issue.title}`}
            className="mt-0.5 shrink-0 cursor-grab rounded p-0.5 text-muted-foreground/60 transition-colors hover:bg-secondary hover:text-foreground active:cursor-grabbing focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
            {...(isOverlay ? {} : attributes)}
            {...(isOverlay ? {} : listeners)}
          >
            <GripVertical className="h-3.5 w-3.5" />
          </button>
          <h3 className="text-sm font-medium leading-snug break-words">{issue.title}</h3>
        </div>

        {!isOverlay && (
          <DropdownMenu>
            <DropdownMenuTrigger asChild>
              <Button
                type="button"
                variant="ghost"
                size="icon"
                aria-label={`Actions for ${issue.title}`}
                className="h-7 w-7 shrink-0 text-muted-foreground opacity-80 group-hover:opacity-100"
              >
                <MoreHorizontal className="h-4 w-4" />
              </Button>
            </DropdownMenuTrigger>
            <DropdownMenuContent align="end" className="w-44">
              <DropdownMenuItem onSelect={() => onEdit?.(issue)}>
                <Pencil className="h-3.5 w-3.5" />
                Edit issue
              </DropdownMenuItem>
              <DropdownMenuSeparator />
              <DropdownMenuLabel>Move to</DropdownMenuLabel>
              {otherColumns.map((col) => (
                <DropdownMenuItem key={col} onSelect={() => onMove?.(issue, col)}>
                  <ArrowRight className="h-3.5 w-3.5 text-muted-foreground" />
                  {COLUMN_LABELS[col]}
                </DropdownMenuItem>
              ))}
              <DropdownMenuSeparator />
              <DropdownMenuItem
                onSelect={() => onDelete?.(issue)}
                className="text-destructive focus:text-destructive"
              >
                <Trash2 className="h-3.5 w-3.5" />
                Delete
              </DropdownMenuItem>
            </DropdownMenuContent>
          </DropdownMenu>
        )}
      </div>

      {issue.description && (
        <p className="mt-2 line-clamp-2 pl-5 text-[13px] leading-relaxed text-muted-foreground">
          {issue.description}
        </p>
      )}

      {issue.attachment_path && (
        <div className="mt-2.5 pl-5">
          {hasImage ? (
            <a
              href={`/uploads/${issue.attachment_path}`}
              target="_blank"
              rel="noreferrer"
              className="block overflow-hidden rounded-md border border-border/70 bg-secondary/40"
            >
              <img
                src={`/uploads/${issue.attachment_path}`}
                alt={issue.attachment_name ?? "Attachment"}
                className="h-24 w-full object-cover transition-transform duration-150 hover:scale-[1.02]"
              />
            </a>
          ) : (
            <a
              href={`/uploads/${issue.attachment_path}`}
              target="_blank"
              rel="noreferrer"
              className="inline-flex max-w-full items-center gap-1.5 rounded-md border border-border bg-secondary/60 px-2 py-1 text-xs text-secondary-foreground hover:bg-secondary"
            >
              <Paperclip className="h-3 w-3 shrink-0" />
              <span className="truncate">{issue.attachment_name ?? issue.attachment_path}</span>
            </a>
          )}
        </div>
      )}

      <div className="mt-3 flex items-center justify-between gap-2 pl-5">
        <Badge variant={issue.priority}>{PRIORITY_LABELS[issue.priority]}</Badge>
        <span className="text-[11px] text-muted-foreground tabular-nums">
          {formatShortDate(issue.updated_at || issue.created_at)}
        </span>
      </div>
    </div>
  )
}
