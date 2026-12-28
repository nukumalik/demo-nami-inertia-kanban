export type IssueStatus = "todo" | "doing" | "done"
export type IssuePriority = "low" | "medium" | "high"

export interface PublicUser {
  id: number
  name: string
  email: string
}

export interface Flash {
  kind: "success" | "error" | string
  message: string
}

export interface Filters {
  status: string
  q: string
}

export interface Counts {
  todo: number
  doing: number
  done: number
  total: number
}

export interface Issue {
  id: number
  user_id: number
  title: string
  description: string
  status: IssueStatus
  priority: IssuePriority
  position: number
  attachment_name: string | null
  attachment_path: string | null
  created_at: number
  updated_at: number
}

export interface SharedProps {
  auth?: PublicUser
  flash?: Flash | null
  csrfToken: string
  [key: string]: unknown
}
